#pragma once

#include <array>
#include "driver/gpio.h"

namespace HardwareConfig
{
    constexpr gpio_num_t FLOW_METER_PIN = GPIO_NUM_12;

    struct ValvePinConfig
    {
        gpio_num_t controlPin1;
        gpio_num_t controlPin2;
        gpio_num_t driverEnablePin;
    };

    constexpr std::array<ValvePinConfig, 6> VALVE_CONFIGS{{
        {GPIO_NUM_4,  GPIO_NUM_5,  GPIO_NUM_0},
        {GPIO_NUM_6,  GPIO_NUM_7,  GPIO_NUM_0},
        {GPIO_NUM_10, GPIO_NUM_11, GPIO_NUM_1},
        {GPIO_NUM_2,  GPIO_NUM_3,  GPIO_NUM_1},
        {GPIO_NUM_23, GPIO_NUM_22, GPIO_NUM_15},
        {GPIO_NUM_21, GPIO_NUM_20, GPIO_NUM_15}
    }};
}