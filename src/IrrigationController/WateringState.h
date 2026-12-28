#pragma once
#include "IrrigationController/StateBase.h"

class WateringState : public StateBase
{
    private:
        int zone_;
        int delay_;
        bool check_watering_limits();
        bool check_watering_targets();
    public:
        WateringState(int zone);
        void on_enter() override;
        void update() override;
        bool process_request();
};