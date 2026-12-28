#include "GeneralConfig.h"
#include "IrrigationController/WateringState.h"
#include "IrrigationController/IrrigationController.h"
#include "IrrigationController/ErrorState.h"
#include "IrrigationController/ClosingValveState.h"
#include "FlowMeter.h"
#include "WaterUsage.h"
#include "esp_log.h"

namespace
{
    constexpr char TAG[] = "IRRIGATION_WATERING";
}

WateringState::WateringState(int valve_index)
{
    this->valve_index_ = valve_index;
}

void WateringState::on_enter()
{
    delay_ = 0;
    controller_->set_state(IrrigationControllerState::Watering);
    controller_->set_indicated_active_zone(valve_index_);
    controller_->start_watering_timer();
    controller_->get_event_listener()->on_watering_started(valve_index_);
}

void WateringState::update()
{
    controller_->get_water_usage().increment_total(valve_index_, controller_->get_water_used_delta());     
    
    if (process_request())
        return;

    if (check_watering_limits())
        return;

    // Allow a few seconds for the flow to stabilize before throwing an error.
    if (delay_ < controller_->get_config().flowCheckDelaySeconds()) 
        ++delay_;
    
    if (delay_ >= controller_->get_config().flowCheckDelaySeconds() 
        && controller_->get_flow_meter().getFlowRate() < controller_->get_config().minWateringFlowRateThreshold())
    {
        controller_->transition_to(new ErrorState(
            "No water flow detected in Watering state.", IrrigationErrorCode::NoWaterFlow, valve_index_));
    }
}

bool WateringState::check_watering_limits()
{
    if (controller_->get_current_cycle_elapsed_seconds() > controller_->get_config().maxWateringDurationSeconds())
    {
        controller_->transition_to(new ErrorState(
            "Watering cycle exceeded the maximum duration.", IrrigationErrorCode::MaximumDurationExceeded, valve_index_));
        return true;
    }

    if (controller_->get_water_usage().get_current_cycle_total_l() > controller_->get_config().maxWateringVolumeLiters())
    {
        controller_->transition_to(new ErrorState(
            "Watering cycle exceeded the maximum volume.", IrrigationErrorCode::MaximumVolumeExceeded, valve_index_));
        return true;
    }

    return false;
}

bool WateringState::process_request()
{
    auto request_opt = controller_->get_next_request();

    if (request_opt.has_value())
    {
        IrrigationRequest request = request_opt.value();    

        switch (request.type)
        {
            case RequestType::StartWatering:
                ESP_LOGW(TAG, "Ignoring start request for zone %u while zone %u is watering.", request.zone + 1, valve_index_ + 1);
                controller_->get_event_listener()->on_request_result(
                    {
                        request.request_id, 
                        request.zone, 
                        IrrigationRequestStatus::Rejected, 
                        IrrigationRequestRejectionReason::StartRequestedWhileWatering
                    }
                );
                return false;
            case RequestType::StopWatering:
                if (request.zone == valve_index_)
                {                    
                    controller_->transition_to(new ClosingValveState(request.zone));
                    controller_->get_event_listener()->on_request_result(
                        {
                            request.request_id, 
                            request.zone, 
                            IrrigationRequestStatus::Accepted, 
                            IrrigationRequestRejectionReason::None
                        }
                    );
                    return true;
                }
                else
                {
                    ESP_LOGW(TAG, "Ignoring stop request for zone %u while zone %u is watering.", request.zone + 1, valve_index_ + 1);
                    controller_->get_event_listener()->on_request_result(
                        {
                            request.request_id, 
                            request.zone, 
                            IrrigationRequestStatus::Rejected, 
                            IrrigationRequestRejectionReason::StopRequestedForInactiveZone
                        }
                    );
                    return false;
                }
        }
    }
    return false;
}
