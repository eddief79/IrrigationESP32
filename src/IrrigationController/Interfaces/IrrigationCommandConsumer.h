#pragma once
#include <cstdint>
#include "IrrigationController/Interfaces/IrrigationRequest.h"

class IrrigationCommandConsumer
{
    public:
        virtual bool request_start_watering(Guid request_id, uint8_t zone) = 0;
        virtual bool request_start_watering(Guid request_id, uint8_t zone, IrrigationTargetType target_type, uint16_t target_value) = 0;
        virtual bool request_stop_watering(Guid request_id, uint8_t zone) = 0;
        virtual ~IrrigationCommandConsumer() = default;
};