#pragma once

#include "IrrigationController/Interfaces/IrrigationCommandConsumer.h"

enum class IrrigationRequestStatus
{
    Queued,
    Accepted,
    Rejected,
    Invalid
};

enum class IrrigationRequestRejectionReason
{
    None,
    QueueFull,
    InactiveZone,
    InvalidTarget,
    ErrorStateActive,
    StopRequestedWhileIdle,
    StopRequestedForInactiveZone,
    StartRequestedWhileWatering
};

struct IrrigationRequestResult
{
    Guid request_id;
    uint8_t zone;
    IrrigationRequestStatus status;
    IrrigationRequestRejectionReason rejection_reason = IrrigationRequestRejectionReason::None;
};
