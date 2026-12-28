#pragma once
#include "IrrigationController/StateBase.h"

class ClosingValveState : public StateBase
{
    private:
        int zone_;
    public:
        ClosingValveState(int zone);
        void on_enter() override;
        void update() override;
};