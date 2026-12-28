#pragma once
#include <cstdint>

enum class IrrigationTargetType
{
    None,
    Volume,
    Duration
};

class IrrigationCommandConsumer
{
    public:
        virtual bool request_start_watering(uint8_t zone) = 0;
        virtual bool request_start_watering(uint8_t zone, IrrigationTargetType target_type, uint16_t target_value) = 0;
        virtual bool request_stop_watering(uint8_t zone) = 0;
        virtual ~IrrigationCommandConsumer() = default;
};