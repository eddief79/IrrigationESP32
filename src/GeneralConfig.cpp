#include "GeneralConfig.h"
#include <nvs.h>
#include "esp_log.h"

namespace
{
    constexpr char TAG[] = "GeneralConfig";

    constexpr char NVS_NAMESPACE[] = "config";
    constexpr char KEY_VERSION[] = "version";
    constexpr char KEY_ACTIVE_ZONE_COUNT[] = "active_zone_count";
    constexpr char KEY_FLOW_CHECK_DELAY_SECONDS[] = "flow_check_delay_seconds";
    constexpr char KEY_ERROR_RECOVERY_CLEAR_SECONDS[] = "error_recovery_clear_seconds";
    constexpr char KEY_MAX_WATERING_DURATION_SECONDS[] = "max_watering_duration_seconds";
    constexpr char KEY_MAX_WATERING_VOLUME_LITERS[] = "max_watering_volume_liters";
    constexpr char KEY_ZERO_FLOW_RATE_THRESHOLD[] = "zero_flow_rate_threshold";
    constexpr char KEY_MIN_WATERING_FLOW_RATE_THRESHOLD[] = "min_watering_flow_rate_threshold";
    constexpr char KEY_FLOW_METER_PULSES_PER_LITER[] = "flow_meter_pulses_per_liter";
}

void GeneralConfig::load_config()
{
    nvs_handle_t handle;
    ESP_ERROR_CHECK(nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle));

    uint16_t storedVersion = 0;
    esp_err_t err = nvs_get_u16(handle, KEY_VERSION, &storedVersion);
    bool firstStart = err == ESP_ERR_NVS_NOT_FOUND;

    if (firstStart)
    {
        ESP_LOGI(TAG, "No saved configuration found; storing defaults");
        nvs_close(handle);
        version_ = CURRENT_CONFIG_VERSION;
        save_config();
        return;
    }

    ESP_ERROR_CHECK(err);
    version_ = storedVersion;

    if (storedVersion > CURRENT_CONFIG_VERSION)
    {
        ESP_LOGW(TAG, "Saved configuration version %u is newer than supported version %u",
            storedVersion, CURRENT_CONFIG_VERSION);
    }

    err = nvs_get_u8(handle, KEY_ACTIVE_ZONE_COUNT, &activeZoneCount_);
    if (err != ESP_ERR_NVS_NOT_FOUND)
        ESP_ERROR_CHECK(err);

    err = nvs_get_u8(handle, KEY_FLOW_CHECK_DELAY_SECONDS, &flowCheckDelaySeconds_);
    if (err != ESP_ERR_NVS_NOT_FOUND)
        ESP_ERROR_CHECK(err);

    err = nvs_get_u8(handle, KEY_ERROR_RECOVERY_CLEAR_SECONDS, &errorRecoveryClearSeconds_);
    if (err != ESP_ERR_NVS_NOT_FOUND)
        ESP_ERROR_CHECK(err);

    err = nvs_get_u32(handle, KEY_MAX_WATERING_DURATION_SECONDS, &maxWateringDurationSeconds_);
    if (err != ESP_ERR_NVS_NOT_FOUND)
        ESP_ERROR_CHECK(err);

    err = nvs_get_float(handle, KEY_MAX_WATERING_VOLUME_LITERS, &maxWateringVolumeLiters_);
    if (err != ESP_ERR_NVS_NOT_FOUND)
        ESP_ERROR_CHECK(err);

    err = nvs_get_float(handle, KEY_ZERO_FLOW_RATE_THRESHOLD, &zeroFlowRateThreshold_);
    if (err != ESP_ERR_NVS_NOT_FOUND)
        ESP_ERROR_CHECK(err);

    err = nvs_get_float(handle, KEY_MIN_WATERING_FLOW_RATE_THRESHOLD, &minWateringFlowRateThreshold_);
    if (err != ESP_ERR_NVS_NOT_FOUND)
        ESP_ERROR_CHECK(err);

    err = nvs_get_float(handle, KEY_FLOW_METER_PULSES_PER_LITER, &flowMeterPulsesPerLiter_);
    if (err != ESP_ERR_NVS_NOT_FOUND)
        ESP_ERROR_CHECK(err);

    nvs_close(handle);

    if (storedVersion < CURRENT_CONFIG_VERSION)
    {
        ESP_LOGI(TAG, "Migrating configuration from version %u to %u",
            storedVersion, CURRENT_CONFIG_VERSION);
        version_ = CURRENT_CONFIG_VERSION;
        save_config();
    }
}

void GeneralConfig::save_config()
{
    nvs_handle_t handle;
    ESP_ERROR_CHECK(nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle));

    ESP_ERROR_CHECK(nvs_set_u16(handle, KEY_VERSION, version_));
    ESP_ERROR_CHECK(nvs_set_u8(handle, KEY_ACTIVE_ZONE_COUNT, activeZoneCount_));
    ESP_ERROR_CHECK(nvs_set_u8(handle, KEY_FLOW_CHECK_DELAY_SECONDS, flowCheckDelaySeconds_));
    ESP_ERROR_CHECK(nvs_set_u8(handle, KEY_ERROR_RECOVERY_CLEAR_SECONDS, errorRecoveryClearSeconds_));
    ESP_ERROR_CHECK(nvs_set_u32(handle, KEY_MAX_WATERING_DURATION_SECONDS, maxWateringDurationSeconds_));
    ESP_ERROR_CHECK(nvs_set_float(handle, KEY_MAX_WATERING_VOLUME_LITERS, maxWateringVolumeLiters_));
    ESP_ERROR_CHECK(nvs_set_float(handle, KEY_ZERO_FLOW_RATE_THRESHOLD, zeroFlowRateThreshold_));
    ESP_ERROR_CHECK(nvs_set_float(handle, KEY_MIN_WATERING_FLOW_RATE_THRESHOLD, minWateringFlowRateThreshold_));
    ESP_ERROR_CHECK(nvs_set_float(handle, KEY_FLOW_METER_PULSES_PER_LITER, flowMeterPulsesPerLiter_));

    ESP_ERROR_CHECK(nvs_commit(handle));
    nvs_close(handle);
}

uint16_t GeneralConfig::configVersion() const
{
    return version_;
}

uint8_t GeneralConfig::activeZoneCount() const
{
    return activeZoneCount_;
}

uint8_t GeneralConfig::flowCheckDelaySeconds() const
{
    return flowCheckDelaySeconds_;
}

uint8_t GeneralConfig::errorRecoveryClearSeconds() const
{
    return errorRecoveryClearSeconds_;
}

uint32_t GeneralConfig::maxWateringDurationSeconds() const
{
    return maxWateringDurationSeconds_;
}

float GeneralConfig::maxWateringVolumeLiters() const
{
    return maxWateringVolumeLiters_;
}

float GeneralConfig::zeroFlowRateThreshold() const
{
    return zeroFlowRateThreshold_;
}

float GeneralConfig::minWateringFlowRateThreshold() const
{
    return minWateringFlowRateThreshold_;
}

float GeneralConfig::flowMeterPulsesPerLiter() const
{
    return flowMeterPulsesPerLiter_;
}
