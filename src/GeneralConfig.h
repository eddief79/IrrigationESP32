#pragma once
#include "cstdint"

class GeneralConfig
{
    private:
        uint16_t version_ = CURRENT_CONFIG_VERSION;
        uint8_t activeZoneCount_ = 6;
        uint8_t flowCheckDelaySeconds_ = 3;
        uint8_t errorRecoveryClearSeconds_ = 3;
        uint32_t maxWateringDurationSeconds_ = 60 * 60;
        float maxWateringVolumeLiters_ = 100.0f;
        float zeroFlowRateThreshold_ = 0.1f;
        float minWateringFlowRateThreshold_ = 0.5f;
        uint16_t flowMeterPulsesPerLiter_ = 660;

        void save_config();
        void save_config(const char* key, uint8_t value);
        void save_config(const char* key, uint16_t value);
        void save_config(const char* key, uint32_t value);
        void save_config(const char* key, float value);

    public:
        static constexpr uint16_t CURRENT_CONFIG_VERSION = 1;

        /// Returns the version of the configuration format loaded from NVS.
        uint16_t configVersion() const;

        /// Returns the number of active zones in the irrigation system.
        uint8_t activeZoneCount() const;

        /// Returns the number of seconds to wait before checking for water flow in the 'Idle' and 'Watering' states.
        /// This allows the flow to stabilize and reduces the chance of raising false errors.
        uint8_t flowCheckDelaySeconds() const;

        /// Returns the number of seconds the flow must remain below the idle threshold before clearing an error state.
        uint8_t errorRecoveryClearSeconds() const;

        /// Returns the maximum duration for a watering cycle before entering the error state.
        uint32_t maxWateringDurationSeconds() const;

        /// Returns the maximum volume for a watering cycle before entering the error state.
        float maxWateringVolumeLiters() const;

        /// Returns the flow rate threshold, in liters per minute, below which the flow is considered to be zero.
        float zeroFlowRateThreshold() const;

        /// Returns the flow rate threshold, in liters per minute, below which the flow is considered too low for effective watering.
        float minWateringFlowRateThreshold() const;

        /// Returns the number of pulses the flow meter generates per liter of water.
        uint16_t flowMeterPulsesPerLiter() const;

        void setActiveZoneCount(uint8_t value);
        void setFlowCheckDelaySeconds(uint8_t value);
        void setErrorRecoveryClearSeconds(uint8_t value);
        void setMaxWateringDurationSeconds(uint32_t value);
        void setMaxWateringVolumeLiters(float value);
        void setZeroFlowRateThreshold(float value);
        void setMinWateringFlowRateThreshold(float value);
        void setFlowMeterPulsesPerLiter(uint16_t value);

        void load_config();
};
