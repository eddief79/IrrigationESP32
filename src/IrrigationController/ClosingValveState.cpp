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
    controller_->get_event_listener()->on_watering_completed(
        zone_, 
        controller_->get_water_usage().get_current_cycle_total_l(),
        controller_->get_current_cycle_elapsed_seconds()
    );
    controller_->get_water_usage().reset_current_cycle_total();
    controller_->transition_to(new IdleState());
}

void ClosingValveState::update()
{
}
