#include "GeneralConfig.h"
#include "HardwareConfig.h"
#include "IrrigationController/IrrigationController.h"
#include "IrrigationController/StateBase.h"
#include "IrrigationController/IdleState.h"
#include "IrrigationController/Interfaces/IrrigationEventListener.h"
#include "FlowMeter.h"
#include "WaterUsage.h"
#include "esp_timer.h"
#include "esp_err.h"

IrrigationController::IrrigationController(const GeneralConfig& config, FlowMeter& flowMeter, WaterUsage& waterUsage)
    : config_(config),
      flowMeter_(flowMeter),
      waterUsage_(waterUsage),
      state_(nullptr),
      valves_(HardwareConfig::VALVE_CONFIGS.size(), Valve())
{
    requestQueue_ = xQueueCreate(10, sizeof(IrrigationRequest));
    configASSERT(requestQueue_ != nullptr);
    configure_valves();
}

void irrigation_task(void *arg) 
{    
    for (;;) 
    {
        auto& controller = *static_cast<IrrigationController*>(arg);
        controller.update();
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

void IrrigationController::initialize()
{
    configASSERT(!initialized_);
    waterUsage_.load_totals();
    close_all_valves();
    transition_to(new IdleState());
    ESP_ERROR_CHECK(gpio_isr_handler_add(HardwareConfig::FLOW_METER_PIN, FlowMeter::isrHandler, &flowMeter_));
    initialized_ = true;
}

void IrrigationController::start()
{
    configASSERT(initialized_);
    configASSERT(eventListener_ != nullptr);
    BaseType_t task_result = xTaskCreate(irrigation_task, "irrigation", 4096, this, 3, nullptr);
    configASSERT(task_result == pdPASS);
}

void IrrigationController::transition_to(StateBase *state)
{
    if (state_ != nullptr)
      delete state_;
    state_ = state;
    state_->set_controller(this);
    state_->on_enter(); 
}

void IrrigationController::set_state(IrrigationControllerState state)
{
    indicatedState_ = state;
    
    if (eventListener_ != nullptr)
    {
        eventListener_->on_state_changed(state);
    }
}

void IrrigationController::set_indicated_active_zone(uint8_t zone)
{
    indicatedActiveZone_ = zone;

    if (eventListener_ != nullptr)
    {
        eventListener_->on_active_zone_changed(zone);
    }
}

void IrrigationController::set_target(const Guid& request_id, IrrigationTargetType target_type, uint16_t target_value)
{
    request_id_ = request_id;
    target_type_ = target_type;
    target_value_ = target_value;
}

void IrrigationController::reset_target()
{
    request_id_.clear();
    target_type_ = IrrigationTargetType::None;
    target_value_ = 0;
}

IrrigationTargetType IrrigationController::get_target_type() const
{
    return target_type_;
}

uint16_t IrrigationController::get_target_value() const
{
    return target_value_;
}

Guid IrrigationController::get_request_id() const
{
    return request_id_;
}

void IrrigationController::update()
{
    waterUsedDelta_ml_ = flowMeter_.update();
    state_->update();
    
    if (eventListener_ != nullptr)
    {
        Measurements measurements;
        measurements.flow_rate = flowMeter_.getFlowRate();
        measurements.total_volume_l = static_cast<float>(waterUsage_.get_total_volume_ml()) / 1000.0f;

        for (uint8_t zone = 1; zone <= config_.activeZoneCount(); ++zone)
        {
            measurements.zone_volume_l[zone - 1] = static_cast<float>(waterUsage_.get_zone_volume_ml(zone)) / 1000.0f;
        }

        eventListener_->on_measurements_updated(measurements);
    }
}

void IrrigationController::open_valve(uint8_t zone)
{
    if (zone >= 1 && zone <= valves_.size())
        valves_[zone - 1].open();
}

void IrrigationController::close_valve(uint8_t zone)
{
    if (zone >= 1 && zone <= valves_.size())
        valves_[zone - 1].close();
}

void IrrigationController::close_all_valves()
{
    for (uint8_t zone = 0; zone < HardwareConfig::VALVE_CONFIGS.size(); ++zone)
    {
        valves_[zone].close();
    }
}

bool IrrigationController::request_start_watering(const Guid& request_id, uint8_t  zone)
{
    IrrigationRequest request{
        RequestType::StartWatering,
        zone,
        request_id,
        IrrigationTargetType::None,
        0
    };

    return xQueueSend(requestQueue_, &request, 0) == pdPASS;
}

bool IrrigationController::request_start_watering(const Guid& request_id, uint8_t zone, IrrigationTargetType target_type, uint16_t target_value)
{
    IrrigationRequest request{
        RequestType::StartWatering,
        zone,
        request_id,
        target_type,
        target_value
    };

    bool result = xQueueSend(requestQueue_, &request, 0) == pdPASS;

    if (eventListener_ != nullptr)
    {
        eventListener_->on_request_result({request.request_id, zone, 
            result ? IrrigationRequestStatus::Queued : IrrigationRequestStatus::Rejected,
            result ? IrrigationRequestRejectionReason::None : IrrigationRequestRejectionReason::QueueFull});
    }

    return result;
}

bool IrrigationController::request_stop_watering(uint8_t  zone)
{
    IrrigationRequest request{
        RequestType::StopWatering,
        zone,
        "",
        IrrigationTargetType::None,
        0
    };

    bool result = xQueueSend(requestQueue_, &request, 0) == pdPASS;

    if (eventListener_ != nullptr)
    {
        eventListener_->on_request_result({request.request_id, zone, 
            result ? IrrigationRequestStatus::Queued : IrrigationRequestStatus::Rejected,
            result ? IrrigationRequestRejectionReason::None : IrrigationRequestRejectionReason::QueueFull});
    }

    return result;
}

std::optional<IrrigationRequest> IrrigationController::get_next_request()
{
    IrrigationRequest request;

    if (xQueueReceive(requestQueue_, &request, 0) != pdPASS)
        return std::nullopt;

    return request;
}

void IrrigationController::set_event_listener(IrrigationEventListener *listener)
{
    eventListener_ = listener;
}

IrrigationEventListener *IrrigationController::get_event_listener()
{
    return eventListener_;
}

const GeneralConfig &IrrigationController::get_config()
{
    return config_;
}

FlowMeter &IrrigationController::get_flow_meter()
{
    return flowMeter_;
}

WaterUsage &IrrigationController::get_water_usage()
{
    return waterUsage_;
}

uint64_t IrrigationController::get_water_used_delta()
{
    return waterUsedDelta_ml_;
}

void IrrigationController::start_watering_timer()
{
    wateringStartTimeUs_ = esp_timer_get_time();
}

uint64_t IrrigationController::get_current_cycle_elapsed_seconds() const
{
    if (wateringStartTimeUs_ == 0)
        return 0;

    const int64_t elapsedUs = esp_timer_get_time() - wateringStartTimeUs_;
    return elapsedUs > 0 ? static_cast<uint64_t>(elapsedUs) / 1000000ULL : 0;
}

void IrrigationController::configure_valves()
{
    for (uint8_t zone = 0; zone < HardwareConfig::VALVE_CONFIGS.size(); ++zone)
    {
        const auto& pins = HardwareConfig::VALVE_CONFIGS[zone];
        valves_[zone] = Valve(
            pins.controlPin1,
            pins.controlPin2,
            pins.driverEnablePin
        );
    }
}

IrrigationController::~IrrigationController()
{
    delete state_;
    valves_.clear();
}
