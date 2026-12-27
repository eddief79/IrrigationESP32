#pragma once
#include <cstdint>

enum class IrrigationLimitType
{
    None,
    Duration,
    Volume
};

class IrrigationCommandConsumer
{
    public:
        virtual bool request_start_watering(uint8_t zone) = 0;
        virtual bool request_start_watering(uint8_t zone, IrrigationLimitType limit_type, uint8_t limit_value) = 0;
        virtual bool request_stop_watering(uint8_t zone) = 0;
        virtual ~IrrigationCommandConsumer() = default;
};