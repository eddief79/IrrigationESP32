#pragma once

#include "IrrigationController/Interfaces/IrrigationCommandConsumer.h"

enum class IrrigationRequestStatus
{
    Accepted,
    Rejected,
    Invalid,
    QueueFull
};

struct IrrigationRequestResult
{
    Guid request_id;
    uint8_t zone;
    IrrigationRequestStatus status;
};
