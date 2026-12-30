#pragma once

#include <cstdint>

enum class WateringCycleStatus
{
    Completed,
    Aborted
};

enum class WateringAbortReason
{
    None,
    WaterFlowWhileIdle,
    NoWaterFlow,
    MaximumDurationExceeded,
    MaximumVolumeExceeded
};

struct WateringCycleResult
{
    Guid request_id;
    uint8_t zone;
    float volume_l;
    uint16_t duration_min;
    WateringCycleStatus status;
    WateringAbortReason abort_reason;
};
