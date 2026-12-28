#pragma once
#include <cstdint>
#include <string>

using Guid = std::string;

enum class IrrigationTargetType
{
    None,
    Volume,
    Duration
};

class IrrigationCommandConsumer
{
    public:
        virtual bool request_start_watering(const Guid& request_id, uint8_t zone) = 0;
        virtual bool request_start_watering(const Guid& request_id, uint8_t zone, IrrigationTargetType target_type, uint16_t target_value) = 0;
        virtual bool request_stop_watering(uint8_t zone) = 0;
        virtual ~IrrigationCommandConsumer() = default;
};