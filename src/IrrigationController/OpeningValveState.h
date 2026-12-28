#pragma once
#include "IrrigationController/StateBase.h"

class OpeningValveState : public StateBase
{
    private:
        int zone_;
    public:
        OpeningValveState(int zone);
        void on_enter() override;
        void update() override;
};