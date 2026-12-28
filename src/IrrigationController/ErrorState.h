#pragma once
#include "IrrigationController/StateBase.h"
#include "cstdint"
#include "string"

enum class IrrigationControllerState;

enum class IrrigationErrorCode : uint8_t
{
    NoError = 0,
    WaterFlowWhileIdle = 1,
    NoWaterFlow = 2,
    MaximumDurationExceeded = 3,
    MaximumVolumeExceeded = 4
};

class ErrorState : public StateBase
{
    private:
        uint8_t zone_ = 0xFF;
        IrrigationErrorCode error_code_;
        IrrigationControllerState previous_state_;
        int64_t flowClearStartTimeUs_ = 0;
        int64_t nowUs_ = 0;
        bool flowClearTimerActive_ = false;
        void update_timer();
        bool no_flow();
        bool restart_conditions_met();

    public:
        ErrorState(uint8_t zone, IrrigationErrorCode error_code, IrrigationControllerState previous_state);
        void on_enter() override;
        void update() override;
};