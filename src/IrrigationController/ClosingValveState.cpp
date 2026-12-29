#include "IrrigationController/ClosingValveState.h"
#include "IrrigationController/ErrorState.h"
#include "WaterUsage.h"
#include "IrrigationController/IdleState.h"
#include "IrrigationController/IrrigationController.h"
#include "IrrigationController/OpeningValveState.h"

ClosingValveState::ClosingValveState(int zone)
{
    zone_ = zone;
}

void ClosingValveState::on_enter()
{
    controller_->close_valve(zone_);
    controller_->get_water_usage().save_totals();
    controller_->get_event_listener()->on_watering_finished({        
        controller_->get_request_id(),
        static_cast<uint8_t>(zone_),
        controller_->get_water_usage().get_current_cycle_total_l(),
        static_cast<uint16_t>(controller_->get_current_cycle_elapsed_seconds() / 60),
        WateringCycleStatus::Completed,
        WateringAbortReason::None
    });
    controller_->get_water_usage().reset_current_cycle_total();
    controller_->reset_target();
    controller_->transition_to(new IdleState());
}

void ClosingValveState::update()
{
}
