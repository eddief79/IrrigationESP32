#pragma once
#include "cstdint"
#include "IrrigationController/Interfaces/IrrigationRequest.h"
#include "IrrigationController/Interfaces/IrrigationRequestResult.h"
#include "IrrigationController/Interfaces/WateringCycleResult.h"

enum class IrrigationControllerState
{
    Unknown,
    Idle,
    Watering,
    Error
};

struct Measurements
{
    float flow_rate;
    float total_volume_l;
    float zone_volume_l[6];
};

class IrrigationEventListener
{
    public:
        virtual ~IrrigationEventListener() = default;
        virtual void on_state_changed(IrrigationControllerState new_state) = 0;
        virtual void on_active_zone_changed(uint8_t zone) = 0;
        virtual void on_request_rejected(const IrrigationRequest& request) = 0;
        virtual void on_request_result(const IrrigationRequestResult& result) = 0;
        virtual void on_error(uint8_t error_code, uint8_t zone) = 0;
        virtual void on_watering_started(uint8_t zone) = 0;
        virtual void on_watering_finished(const WateringCycleResult& result) = 0;
        virtual void on_measurements_updated(const Measurements& measurements) = 0;
};