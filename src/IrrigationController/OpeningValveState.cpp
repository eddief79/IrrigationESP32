#include "IrrigationController/OpeningValveState.h"
#include "IrrigationController/ClosingValveState.h"
#include "IrrigationController/WateringState.h"
#include "IrrigationController/ErrorState.h"
#include "IrrigationController/IrrigationController.h"

OpeningValveState::OpeningValveState(int zone)
{
    this->zone_ = zone;
}

void OpeningValveState::on_enter()
{
    controller_->open_valve(zone_);
    controller_->transition_to(new WateringState(zone_));
}

void OpeningValveState::update()
{    
}

