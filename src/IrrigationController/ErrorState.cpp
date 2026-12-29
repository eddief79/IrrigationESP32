#include "IrrigationController/IdleState.h"
#include "IrrigationController/ErrorState.h"
#include "GeneralConfig.h"
#include "IrrigationController/IrrigationController.h"
#include "IrrigationController/Interfaces/IrrigationEventListener.h"
#include "FlowMeter.h"
#include "WaterUsage.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "utility"
#include <array>

namespace
{
    constexpr char TAG[] = "IRRIGATION_ERROR";
    constexpr std::array<const char*, 8> ERROR_MESSAGES = {
        "No error.",
        "Water flow detected while idle.",
        "Stop requested while idle.",
        "No water flow detected while watering.",
        "Watering cycle exceeded the maximum duration.",
        "Watering cycle exceeded the maximum volume.",
        "Start requested while watering.",
        "Stop requested for inactive zone."
    };

    WateringAbortReason to_watering_abort_reason(IrrigationErrorCode error_code)
    {
        switch (error_code)
        {
            case IrrigationErrorCode::NoError:
            case IrrigationErrorCode::WaterFlowWhileIdle:
                return WateringAbortReason::None;
            case IrrigationErrorCode::NoWaterFlow:
                return WateringAbortReason::NoWaterFlow;
            case IrrigationErrorCode::MaximumDurationExceeded:
                return WateringAbortReason::MaximumDurationExceeded;
            case IrrigationErrorCode::MaximumVolumeExceeded:
                return WateringAbortReason::MaximumVolumeExceeded;
        }
        return WateringAbortReason::None;
    }
}

ErrorState::ErrorState(uint8_t zone, IrrigationErrorCode error_code, IrrigationControllerState previous_state)
    : zone_(zone),
      error_code_(error_code),
      previous_state_(previous_state)
{
}

void ErrorState::on_enter()
{
	controller_->set_state(IrrigationControllerState::Error);
	controller_->set_indicated_active_zone(zone_);
	const uint8_t error_index = static_cast<uint8_t>(error_code_);
	ESP_LOGE(TAG, "%s", error_index < ERROR_MESSAGES.size()
		? ERROR_MESSAGES[error_index]
		: "Unknown irrigation error.");

	if (previous_state_ == IrrigationControllerState::Watering)
	{
		controller_->close_valve(zone_);
		controller_->get_water_usage().save_totals();
		controller_->get_event_listener()->on_watering_finished({
			controller_->get_request_id(),
			zone_,
			controller_->get_water_usage().get_current_cycle_total_l(),
			static_cast<uint16_t>(controller_->get_current_cycle_elapsed_seconds() / 60),
			WateringCycleStatus::Aborted,
			to_watering_abort_reason(error_code_)
		});
		controller_->get_water_usage().reset_current_cycle_total();
		controller_->reset_target();
	}
	else if (error_code_ == IrrigationErrorCode::WaterFlowWhileIdle)
	{
		controller_->close_all_valves();
	}

	controller_->get_event_listener()->on_error(static_cast<uint8_t>(error_code_), zone_);
}

void ErrorState::update()
{
	while (const auto request_opt = controller_->get_next_request())
	{
		controller_->get_event_listener()->on_request_result(
			{
				request_opt->request_id, 
				request_opt->zone, 
				IrrigationRequestStatus::Rejected, 
				IrrigationRequestRejectionReason::ErrorStateActive
			}
		);
		ESP_LOGW(TAG, "Discarding irrigation request while error is latched.");
		//TODO: Might be obsolete. Consider setting the switch state in onrequestresult.
		controller_->get_event_listener()->on_request_rejected(request_opt.value());
	}

	update_timer();

	if (restart_conditions_met())
	{
		ESP_LOGI(TAG, "Restart conditions met; returning to idle");
		controller_->transition_to(new IdleState());
	}
}

void ErrorState::update_timer()
{
	if (controller_->get_flow_meter().getFlowRate() >  controller_->get_config().zeroFlowRateThreshold())
	{
		flowClearStartTimeUs_ = 0;
		flowClearTimerActive_ = false;
		return;
	}

	nowUs_ = esp_timer_get_time();
	
	if (!flowClearTimerActive_)
	{
		flowClearStartTimeUs_ = nowUs_;
		flowClearTimerActive_ = true;
	}
}

bool ErrorState::no_flow()
{
	if (!flowClearTimerActive_)
		return false;

    const uint64_t clearDurationUs = static_cast<uint64_t>(controller_->get_config().errorRecoveryClearSeconds()) * 1000000ULL;
	return nowUs_ - flowClearStartTimeUs_ >= static_cast<int64_t>(clearDurationUs);
}

bool ErrorState::restart_conditions_met()
{
    return no_flow();
}
