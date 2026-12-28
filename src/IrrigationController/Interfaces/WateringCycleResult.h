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
    NoWaterFlow,
    MaximumDurationExceeded,
    MaximumVolumeExceeded
};

struct WateringCycleResult
{
    uint8_t zone;
    float volume_l;
    uint16_t duration_min;
    WateringCycleStatus status;
    WateringAbortReason abort_reason;
};
