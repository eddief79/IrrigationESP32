#include "GeneralConfig.h"
#include <nvs.h>
#include "esp_log.h"

namespace
{
    constexpr char TAG[] = "GeneralConfig";

    constexpr char NVS_NAMESPACE[] = "config";
    constexpr char KEY_VERSION[] = "version";
    constexpr char KEY_ACTIVE_ZONE_COUNT[] = "active_zones";
    constexpr char KEY_FLOW_CHECK_DELAY_SECONDS[] = "flow_delay";
    constexpr char KEY_ERROR_RECOVERY_CLEAR_SECONDS[] = "error_clear";
    constexpr char KEY_MAX_WATERING_DURATION_SECONDS[] = "max_duration";
    constexpr char KEY_MAX_WATERING_VOLUME_LITERS[] = "max_volume";
    constexpr char KEY_ZERO_FLOW_RATE_THRESHOLD[] = "zero_flow";
    constexpr char KEY_MIN_WATERING_FLOW_RATE_THRESHOLD[] = "min_flow";
    constexpr char KEY_FLOW_METER_PULSES_PER_LITER[] = "flow_pulses";
}

void GeneralConfig::load_config()
{
    activeZoneCount_ = 6;
    flowCheckDelaySeconds_ = 3;
    errorRecoveryClearSeconds_ = 3;
    maxWateringDurationSeconds_ = 60 * 60;
    maxWateringVolumeLiters_ = 100.0f;
    zeroFlowRateThreshold_ = 0.1f;
    minWateringFlowRateThreshold_ = 0.5f;
    flowMeterPulsesPerLiter_ = 660;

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
    if (activeZoneCount_ < 1 || activeZoneCount_ > 6)
    {
        ESP_LOGW(TAG, "Invalid saved active zone count %u; using default 6", activeZoneCount_);
        activeZoneCount_ = 6;
    }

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

    err = nvs_get_u16(handle, KEY_FLOW_METER_PULSES_PER_LITER, &flowMeterPulsesPerLiter_);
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
    ESP_ERROR_CHECK(nvs_set_u16(handle, KEY_FLOW_METER_PULSES_PER_LITER, flowMeterPulsesPerLiter_));

    ESP_ERROR_CHECK(nvs_commit(handle));

    uint8_t savedActiveZoneCount = 0;
    esp_err_t err = nvs_get_u8(handle, KEY_ACTIVE_ZONE_COUNT, &savedActiveZoneCount);
    if (err == ESP_OK && savedActiveZoneCount != activeZoneCount_)
        ESP_LOGE(TAG, "Active zone count NVS readback mismatch: expected %u, stored %u",
            activeZoneCount_, savedActiveZoneCount);

    nvs_close(handle);
}

void GeneralConfig::save_config(const char* key, uint8_t value)
{
    nvs_handle_t handle;
    ESP_ERROR_CHECK(nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle));
    ESP_ERROR_CHECK(nvs_set_u8(handle, key, value));
    ESP_ERROR_CHECK(nvs_commit(handle));
    nvs_close(handle);
}

void GeneralConfig::save_config(const char* key, uint16_t value)
{
    nvs_handle_t handle;
    ESP_ERROR_CHECK(nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle));
    ESP_ERROR_CHECK(nvs_set_u16(handle, key, value));
    ESP_ERROR_CHECK(nvs_commit(handle));
    nvs_close(handle);
}

void GeneralConfig::save_config(const char* key, uint32_t value)
{
    nvs_handle_t handle;
    ESP_ERROR_CHECK(nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle));
    ESP_ERROR_CHECK(nvs_set_u32(handle, key, value));
    ESP_ERROR_CHECK(nvs_commit(handle));
    nvs_close(handle);
}

void GeneralConfig::save_config(const char* key, float value)
{
    nvs_handle_t handle;
    ESP_ERROR_CHECK(nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle));
    ESP_ERROR_CHECK(nvs_set_float(handle, key, value));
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

uint16_t GeneralConfig::flowMeterPulsesPerLiter() const
{
    return flowMeterPulsesPerLiter_;
}

void GeneralConfig::setActiveZoneCount(uint8_t value)
{
    activeZoneCount_ = value;
    save_config(KEY_ACTIVE_ZONE_COUNT, activeZoneCount_);
}

void GeneralConfig::setFlowCheckDelaySeconds(uint8_t value)
{
    flowCheckDelaySeconds_ = value;
    save_config(KEY_FLOW_CHECK_DELAY_SECONDS, flowCheckDelaySeconds_);
}

void GeneralConfig::setErrorRecoveryClearSeconds(uint8_t value)
{
    errorRecoveryClearSeconds_ = value;
    save_config(KEY_ERROR_RECOVERY_CLEAR_SECONDS, errorRecoveryClearSeconds_);
}

void GeneralConfig::setMaxWateringDurationSeconds(uint32_t value)
{
    maxWateringDurationSeconds_ = value;
    save_config(KEY_MAX_WATERING_DURATION_SECONDS, maxWateringDurationSeconds_);
}

void GeneralConfig::setMaxWateringVolumeLiters(float value)
{
    maxWateringVolumeLiters_ = value;
    save_config(KEY_MAX_WATERING_VOLUME_LITERS, maxWateringVolumeLiters_);
}

void GeneralConfig::setZeroFlowRateThreshold(float value)
{
    zeroFlowRateThreshold_ = value;
    save_config(KEY_ZERO_FLOW_RATE_THRESHOLD, zeroFlowRateThreshold_);
}

void GeneralConfig::setMinWateringFlowRateThreshold(float value)
{
    minWateringFlowRateThreshold_ = value;
    save_config(KEY_MIN_WATERING_FLOW_RATE_THRESHOLD, minWateringFlowRateThreshold_);
}

void GeneralConfig::setFlowMeterPulsesPerLiter(uint16_t value)
{
    flowMeterPulsesPerLiter_ = value;
    save_config(KEY_FLOW_METER_PULSES_PER_LITER, flowMeterPulsesPerLiter_);
}
