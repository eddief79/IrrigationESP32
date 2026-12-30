#include "IrrigationController/IdleState.h"
#include "IrrigationController/ErrorState.h"
#include "IrrigationController/OpeningValveState.h"
#include "IrrigationController/IrrigationController.h"
#include "FlowMeter.h"
#include "GeneralConfig.h"
#include <esp_log.h>

void IdleState::on_enter()
{
    delay_ = 0;
    controller_->set_state(IrrigationControllerState::Idle);
    controller_->set_indicated_active_zone(0xFF);
}

void IdleState::update()
{
    if (process_request())
        return;

    // Allow a few seconds for the flow to stabilize before throwing an error.
    if (delay_ < controller_->get_config().flowCheckDelaySeconds()) 
        ++delay_;

    if (delay_ >= controller_->get_config().flowCheckDelaySeconds() 
        && controller_->get_flow_meter().getFlowRate() > controller_->get_config().zeroFlowRateThreshold())
    {
        controller_->transition_to(new ErrorState(0xFF, IrrigationErrorCode::WaterFlowWhileIdle, IrrigationControllerState::Idle));
    }
}

bool IdleState::process_request()
{
    auto request_opt = controller_->get_next_request();

    if (request_opt.has_value())
    {
        IrrigationRequest request = request_opt.value();    

        switch (request.type)
        {
            case RequestType::StartWatering:
                controller_->get_event_listener()->on_request_result(
                    {
                        request.request_id, 
                        request.zone, 
                        IrrigationRequestStatus::Accepted, 
                        IrrigationRequestRejectionReason::None
                    }
                );
                controller_->set_target(request.request_id, request.target_type, request.target_value);
                controller_->transition_to(new OpeningValveState(request.zone));
                return true;
            case RequestType::StopWatering:
                controller_->get_event_listener()->on_request_result(
                    {
                        request.request_id, 
                        request.zone, 
                        IrrigationRequestStatus::Rejected, 
                        IrrigationRequestRejectionReason::StopRequestedWhileIdle
                    }
                );
                return false;
        }
    }
    return false;
}
