#include "GeneralConfig.h"
#include "IrrigationController/WateringState.h"
#include "IrrigationController/IrrigationController.h"
#include "IrrigationController/ErrorState.h"
#include "IrrigationController/ClosingValveState.h"
#include "FlowMeter.h"
#include "WaterUsage.h"
#include "esp_log.h"
#include "IrrigationController/ClosingValveState.h"

namespace
{
    constexpr char TAG[] = "IRRIGATION_WATERING";
}

WateringState::WateringState(int zone)
{
    this->zone_ = zone;
}

void WateringState::on_enter()
{
    delay_ = 0;
    controller_->set_state(IrrigationControllerState::Watering);
    controller_->set_indicated_active_zone(zone_);
    controller_->start_watering_timer();
    controller_->get_event_listener()->on_watering_started(zone_);
}

void WateringState::update()
{
    controller_->get_water_usage().increment_total(zone_, controller_->get_water_used_delta());     
    
    if (process_request())
        return;

    if (check_watering_targets())
        return;

    if (check_watering_limits())
        return;

    // Allow a few seconds for the flow to stabilize before throwing an error.
    if (delay_ < controller_->get_config().flowCheckDelaySeconds()) 
        ++delay_;
    
    if (delay_ >= controller_->get_config().flowCheckDelaySeconds() 
        && controller_->get_flow_meter().getFlowRate() < controller_->get_config().minWateringFlowRateThreshold())
    {
        controller_->transition_to(new ErrorState(zone_, IrrigationErrorCode::NoWaterFlow, IrrigationControllerState::Watering));
    }
}

bool WateringState::check_watering_targets()
{
    switch (controller_->get_target_type())
    {
        case IrrigationTargetType::Duration:
            if (controller_->get_current_cycle_elapsed_seconds() >= static_cast<uint64_t>(controller_->get_target_value()) * 60ULL)
            {
                controller_->transition_to(new ClosingValveState(zone_));
                return true;
            }
            break;
        case IrrigationTargetType::Volume:
            if (controller_->get_water_usage().get_current_cycle_total_l() >= controller_->get_target_value())
            {
                controller_->transition_to(new ClosingValveState(zone_));
                return true;
            }
            break;
        case IrrigationTargetType::None:
            break;
    }
    return false;
}

bool WateringState::check_watering_limits()
{
    if (controller_->get_current_cycle_elapsed_seconds() > controller_->get_config().maxWateringDurationSeconds())
    {
        controller_->transition_to(new ErrorState(zone_, IrrigationErrorCode::MaximumDurationExceeded, IrrigationControllerState::Watering));
        return true;
    }

    if (controller_->get_water_usage().get_current_cycle_total_l() > controller_->get_config().maxWateringVolumeLiters())
    {
        controller_->transition_to(new ErrorState(zone_, IrrigationErrorCode::MaximumVolumeExceeded, IrrigationControllerState::Watering));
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
                ESP_LOGW(TAG, "Ignoring start request for zone %u while zone %u is watering.", request.zone, zone_);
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
                if (request.zone == zone_)
                {                    
                    controller_->get_event_listener()->on_request_result(
                        {
                            request.request_id, 
                            request.zone, 
                            IrrigationRequestStatus::Accepted, 
                            IrrigationRequestRejectionReason::None
                        }
                    );
                    controller_->transition_to(new ClosingValveState(request.zone));
                    return true;
                }
                else
                {
                    ESP_LOGW(TAG, "Ignoring stop request for zone %u while zone %u is watering.", request.zone, zone_);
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
