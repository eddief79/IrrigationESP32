#pragma once

#include <cstdint>

using Guid = char*;

enum class RequestType
{
    StartWatering,
    StopWatering
};

enum class IrrigationTargetType
{
    None,
    Volume,
    Duration
};

struct IrrigationRequest
{
    RequestType type;
    uint8_t zone;
    Guid request_id;
    IrrigationTargetType target_type;
    uint16_t target_value;
};