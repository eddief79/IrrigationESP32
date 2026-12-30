#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/timers.h"
#include "Zigbee/ZigbeeController.h"
#include "IrrigationController/Interfaces/IrrigationCommandConsumer.h"
#include "FlowMeter.h"
#include "WaterUsage.h"
#include "GeneralConfig.h"
#include <cstdlib>
#include <cstring>
#include <cmath>
#include "ezbee/zcl/cluster/custom.h"

constexpr char TAG[] = "IRRIGATION_ZIGBEE";
constexpr EventBits_t ZIGBEE_READY_BIT = BIT0;
constexpr uint8_t FIRST_ENDPOINT = 1;
constexpr uint8_t ZONE_COUNT = 6;
constexpr uint32_t ALL_ZIGBEE_CHANNELS = 0x07FFF800U;
constexpr uint16_t IRRIGATION_MEASUREMENTS_CLUSTER_ID = 0xFC00;
constexpr uint16_t IRRIGATION_ZONE_MEASUREMENTS_CLUSTER_ID = 0xFC01;
constexpr uint16_t IRRIGATION_CONFIGURATION_CLUSTER_ID = 0xFC02;
constexpr uint16_t FLOW_RATE_ATTRIBUTE_ID = 0x0000;
constexpr uint16_t TOTAL_VOLUME_ATTRIBUTE_ID = 0x0001;
constexpr uint16_t ACTIVE_ZONE_ATTRIBUTE_ID = 0x0002;
constexpr uint16_t CONTROLLER_STATE_ATTRIBUTE_ID = 0x0003;
constexpr uint16_t ZONE_VOLUME_ATTRIBUTE_ID = 0x0002;
constexpr uint16_t ERROR_CODE_ATTRIBUTE_ID = 0x0004;
constexpr uint16_t ACTIVE_ZONE_COUNT_ATTRIBUTE_ID = 0x0000;
constexpr uint16_t FLOW_CHECK_DELAY_ATTRIBUTE_ID = 0x0001;
constexpr uint16_t ERROR_RECOVERY_CLEAR_ATTRIBUTE_ID = 0x0002;
constexpr uint16_t MAX_WATERING_DURATION_ATTRIBUTE_ID = 0x0003;
constexpr uint16_t MAX_WATERING_VOLUME_ATTRIBUTE_ID = 0x0004;
constexpr uint16_t ZERO_FLOW_THRESHOLD_ATTRIBUTE_ID = 0x0005;
constexpr uint16_t MIN_WATERING_FLOW_THRESHOLD_ATTRIBUTE_ID = 0x0006;
constexpr uint16_t FLOW_METER_PULSES_PER_LITER_ATTRIBUTE_ID = 0x0007;
constexpr uint8_t WATERING_FINISHED_COMMAND_ID = 0x00;
constexpr uint8_t REQUEST_START_WATERING_COMMAND_ID = 0x01;
constexpr uint8_t REQUEST_RESULT_COMMAND_ID = 0x02;
constexpr uint8_t COORDINATOR_ENDPOINT = 1;
constexpr char MANUFACTURER[] = "\x0f" "Open Irrigation";
constexpr char MODEL[] = "\x0f" "IrrigationESP32";

namespace
{
    float initial_flow_rate = 0.0f;
    float initial_total_volume_l = 0.0f;
    uint8_t initial_active_zone = 0xFF;
    uint8_t initial_controller_state = static_cast<uint8_t>(IrrigationControllerState::Unknown);
    uint8_t initial_error_code = 0;
    bool zigbee_endpoint_ready = false;
    uint8_t initial_active_zone_count = 6;
    uint8_t initial_flow_check_delay = 3;
    uint8_t initial_error_recovery_clear = 3;
    uint32_t initial_max_watering_duration = 60 * 60;
    float initial_max_watering_volume = 100.0f;
    float initial_zero_flow_threshold = 0.1f;
    float initial_min_watering_flow_threshold = 0.5f;
    uint16_t initial_flow_meter_pulses_per_liter = 660;

    void write_uint32_little_endian(uint8_t* output, uint32_t value)
    {
        output[0] = static_cast<uint8_t>(value);
        output[1] = static_cast<uint8_t>(value >> 8);
        output[2] = static_cast<uint8_t>(value >> 16);
        output[3] = static_cast<uint8_t>(value >> 24);
    }

    void write_float_little_endian(uint8_t* output, float value)
    {
        uint32_t bits;
        std::memcpy(&bits, &value, sizeof(bits));
        write_uint32_little_endian(output, bits);
    }
}

void ZigbeeController::set_command_consumer(IrrigationCommandConsumer* consumer)
{
    commandConsumer_ = consumer;
}

void ZigbeeController::task_entry(void *pvParameters)
{
    auto *controller = static_cast<ZigbeeController *>(pvParameters);
    controller->initialize_zigbee();
}

void ZigbeeController::retry_network_steering(TimerHandle_t timer)
{
    esp_zigbee_lock_acquire(portMAX_DELAY);
    ezb_bdb_start_top_level_commissioning(EZB_BDB_MODE_NETWORK_STEERING);
    esp_zigbee_lock_release();
}

void ZigbeeController::initialize_zigbee()
{
    esp_zigbee_config_t config = {
        .device_config = {
            .device_type = EZB_NWK_DEVICE_TYPE_END_DEVICE,
            .install_code_policy = false,
            .zed_config = {
                .ed_timeout = EZB_NWK_ED_TIMEOUT_64MIN,
                .keep_alive = 3000,
            },
        },
        .platform_config = {
            .storage_partition_name = "nvs",
            .radio_config = {
                ESP_ZIGBEE_RADIO_MODE_NATIVE,
                {},
            },
        },
    };

    ESP_ERROR_CHECK(esp_zigbee_init(&config));    
    steering_retry_timer = xTimerCreate("zb_steer_retry", pdMS_TO_TICKS(1000), pdFALSE, this, retry_network_steering);
    configASSERT(steering_retry_timer != nullptr);
    ESP_ERROR_CHECK(ezb_bdb_set_primary_channel_set(ALL_ZIGBEE_CHANNELS));
    ESP_ERROR_CHECK(ezb_app_signal_add_handler(zigbee_app_signal_handler));
    ESP_ERROR_CHECK(create_zone_endpoints());
    ESP_ERROR_CHECK(esp_zigbee_start(false));
    ESP_ERROR_CHECK(esp_zigbee_launch_mainloop());
    vTaskDelete(taskHandle_);
}

bool ZigbeeController::zigbee_app_signal_handler(const ezb_app_signal_t *signal)
{
    return instance_ ? instance_->handle_zigbee_app_signal(signal) : true;
}

void ZigbeeController::zigbee_action_handler(ezb_zcl_core_action_callback_id_t callback_id, void *message)
{
    if (!instance_ || callback_id != EZB_ZCL_CORE_SET_ATTR_VALUE_CB_ID)
        return;

    auto *attribute_message = static_cast<ezb_zcl_set_attr_value_message_t*>(message);
    if (attribute_message == nullptr)
        return;

    if (attribute_message->info.cluster_id == EZB_ZCL_CLUSTER_ID_ON_OFF)
        instance_->handle_on_off_attribute(attribute_message);
}

ezb_zcl_status_t ZigbeeController::check_configuration_attribute(uint16_t attr_id, uint8_t ep_id, void *value)
{
    if (instance_ == nullptr || ep_id != static_cast<uint8_t>(FIRST_ENDPOINT + ZONE_COUNT) || value == nullptr)
        return EZB_ZCL_STATUS_INVALID_VALUE;

    switch (attr_id)
    {
        case ACTIVE_ZONE_COUNT_ATTRIBUTE_ID:
            return *static_cast<const uint8_t*>(value) >= 1 &&
                   *static_cast<const uint8_t*>(value) <= ZONE_COUNT
                ? EZB_ZCL_STATUS_SUCCESS : EZB_ZCL_STATUS_INVALID_VALUE;
        case FLOW_CHECK_DELAY_ATTRIBUTE_ID:
        case ERROR_RECOVERY_CLEAR_ATTRIBUTE_ID:
            return EZB_ZCL_STATUS_SUCCESS;
        case MAX_WATERING_DURATION_ATTRIBUTE_ID:
            return *static_cast<const uint32_t*>(value) >= 1
                ? EZB_ZCL_STATUS_SUCCESS : EZB_ZCL_STATUS_INVALID_VALUE;
        case FLOW_METER_PULSES_PER_LITER_ATTRIBUTE_ID:
            return *static_cast<const uint16_t*>(value) > 0
                ? EZB_ZCL_STATUS_SUCCESS : EZB_ZCL_STATUS_INVALID_VALUE;
        case MAX_WATERING_VOLUME_ATTRIBUTE_ID:
        case ZERO_FLOW_THRESHOLD_ATTRIBUTE_ID:
        case MIN_WATERING_FLOW_THRESHOLD_ATTRIBUTE_ID:
            return std::isfinite(*static_cast<const float*>(value)) &&
                   *static_cast<const float*>(value) >= 0.0f
                ? EZB_ZCL_STATUS_SUCCESS : EZB_ZCL_STATUS_INVALID_VALUE;
        default:
            return EZB_ZCL_STATUS_UNSUP_ATTRIB;
    }
}

void ZigbeeController::write_configuration_attribute(uint8_t ep_id, uint16_t attr_id, void *new_value, uint16_t)
{
    if (instance_ == nullptr || ep_id != static_cast<uint8_t>(FIRST_ENDPOINT + ZONE_COUNT) || new_value == nullptr)
        return;

    switch (attr_id)
    {
        case ACTIVE_ZONE_COUNT_ATTRIBUTE_ID:
        {
            const uint8_t value = *static_cast<const uint8_t*>(new_value);
            initial_active_zone_count = value;
            instance_->config_.setActiveZoneCount(value);
            break;
        }
        case FLOW_CHECK_DELAY_ATTRIBUTE_ID:
        {
            const uint8_t value = *static_cast<const uint8_t*>(new_value);
            initial_flow_check_delay = value;
            instance_->config_.setFlowCheckDelaySeconds(value);
            break;
        }
        case ERROR_RECOVERY_CLEAR_ATTRIBUTE_ID:
        {
            const uint8_t value = *static_cast<const uint8_t*>(new_value);
            initial_error_recovery_clear = value;
            instance_->config_.setErrorRecoveryClearSeconds(value);
            break;
        }
        case MAX_WATERING_DURATION_ATTRIBUTE_ID:
        {
            const uint32_t value = *static_cast<const uint32_t*>(new_value);
            initial_max_watering_duration = value;
            instance_->config_.setMaxWateringDurationSeconds(value);
            break;
        }
        case MAX_WATERING_VOLUME_ATTRIBUTE_ID:
        {
            const float value = *static_cast<const float*>(new_value);
            initial_max_watering_volume = value;
            instance_->config_.setMaxWateringVolumeLiters(value);
            break;
        }
        case ZERO_FLOW_THRESHOLD_ATTRIBUTE_ID:
        {
            const float value = *static_cast<const float*>(new_value);
            initial_zero_flow_threshold = value;
            instance_->config_.setZeroFlowRateThreshold(value);
            break;
        }
        case MIN_WATERING_FLOW_THRESHOLD_ATTRIBUTE_ID:
        {
            const float value = *static_cast<const float*>(new_value);
            initial_min_watering_flow_threshold = value;
            instance_->config_.setMinWateringFlowRateThreshold(value);
            break;
        }
        case FLOW_METER_PULSES_PER_LITER_ATTRIBUTE_ID:
        {
            const uint16_t value = *static_cast<const uint16_t*>(new_value);
            initial_flow_meter_pulses_per_liter = value;
            instance_->config_.setFlowMeterPulsesPerLiter(value);
            break;
        }
        default:
            return;
    }
}

void ZigbeeController::set_zigbee_zone_state(uint8_t zone, bool on)
{
    if (instance_ == nullptr || zone < 1 || zone > ZONE_COUNT)
        return;

    if (on && zone > instance_->config_.activeZoneCount())
        return;

    const uint8_t endpoint = zone;
    uint8_t value = on ? 1 : 0;
    esp_zigbee_lock_acquire(portMAX_DELAY);
    const ezb_zcl_status_t status = ezb_zcl_set_attr_value(
        endpoint,
        EZB_ZCL_CLUSTER_ID_ON_OFF,
        EZB_ZCL_CLUSTER_SERVER,
        EZB_ZCL_ATTR_ON_OFF_ON_OFF_ID,
        EZB_ZCL_STD_MANUF_CODE,
        &value,
        false
    );
    esp_zigbee_lock_release();

    if (status != EZB_ZCL_STATUS_SUCCESS)
        ESP_LOGW(TAG, "Failed updating zone %u state (status 0x%02x)", zone, status);
}

void ZigbeeController::send_zigbee_watering_finished(const WateringCycleResult& result)
{
    if (instance_ == nullptr || result.zone < 1 || result.zone > instance_->config_.activeZoneCount())
        return;

    constexpr uint8_t REQUEST_ID_LENGTH = 36;
    uint8_t payload[1 + REQUEST_ID_LENGTH + 1 + 1 + 1 + 2 + 4] = {};
    payload[0] = REQUEST_ID_LENGTH;
    if (result.request_id != nullptr)
    {
        std::memcpy(&payload[1], result.request_id, REQUEST_ID_LENGTH);
    }
    payload[1 + REQUEST_ID_LENGTH] = result.zone;
    payload[2 + REQUEST_ID_LENGTH] = static_cast<uint8_t>(result.status);
    payload[3 + REQUEST_ID_LENGTH] = static_cast<uint8_t>(result.abort_reason);
    payload[4 + REQUEST_ID_LENGTH] = static_cast<uint8_t>(result.duration_min);
    payload[5 + REQUEST_ID_LENGTH] = static_cast<uint8_t>(result.duration_min >> 8);
    write_float_little_endian(&payload[6 + REQUEST_ID_LENGTH], result.volume_l);

    ezb_address_t coordinator_address{};
    coordinator_address.addr_mode = EZB_ADDR_MODE_SHORT;
    coordinator_address.u.short_addr = 0x0000;

    const ezb_zcl_custom_cluster_cmd_t command = {
        .cmd_ctrl = {
            .dst_addr = coordinator_address,
            .dst_ep = COORDINATOR_ENDPOINT,
            .src_ep = result.zone,
            .cluster_id = IRRIGATION_ZONE_MEASUREMENTS_CLUSTER_ID,
            .manuf_code = EZB_ZCL_STD_MANUF_CODE,
            .fc = {
                .manuf_specific = 0,
                .direction = 1,
                .dis_default_rsp = 0,
            },
            .cnf_ctx = {},
        },
        .cmd_id = WATERING_FINISHED_COMMAND_ID,
        .data_length = sizeof(payload),
        .data = payload,
    };

    esp_zigbee_lock_acquire(portMAX_DELAY);
    const ezb_err_t status = ezb_zcl_custom_cluster_cmd_req(&command);
    esp_zigbee_lock_release();

    if (status != ESP_OK)
        ESP_LOGW(TAG, "Failed sending watering-finished event for zone %u (status 0x%x)", result.zone, status);
}

void ZigbeeController::send_zigbee_request_result(const IrrigationRequestResult& result)
{
    if (instance_ == nullptr)
        return;

    constexpr uint8_t REQUEST_ID_LENGTH = 36;
    uint8_t payload[1 + REQUEST_ID_LENGTH + 1 + 1 + 1] = {};
    payload[0] = REQUEST_ID_LENGTH;
    if (result.request_id != nullptr)
    {
        std::memcpy(&payload[1], result.request_id, REQUEST_ID_LENGTH);
    }
    payload[1 + REQUEST_ID_LENGTH] = result.zone;
    payload[2 + REQUEST_ID_LENGTH] = static_cast<uint8_t>(result.status);
    payload[3 + REQUEST_ID_LENGTH] = static_cast<uint8_t>(result.rejection_reason);

    ezb_address_t coordinator_address{};
    coordinator_address.addr_mode = EZB_ADDR_MODE_SHORT;
    coordinator_address.u.short_addr = 0x0000;

    const ezb_zcl_custom_cluster_cmd_t command = {
        .cmd_ctrl = {
            .dst_addr = coordinator_address,
            .dst_ep = COORDINATOR_ENDPOINT,
            .src_ep = static_cast<uint8_t>(FIRST_ENDPOINT + ZONE_COUNT),
            .cluster_id = IRRIGATION_MEASUREMENTS_CLUSTER_ID,
            .manuf_code = EZB_ZCL_STD_MANUF_CODE,
            .fc = {
                .manuf_specific = 0,
                .direction = 1,
                .dis_default_rsp = 0,
            },
            .cnf_ctx = {},
        },
        .cmd_id = REQUEST_RESULT_COMMAND_ID,
        .data_length = sizeof(payload),
        .data = payload,
    };

    esp_zigbee_lock_acquire(portMAX_DELAY);
    const ezb_err_t status = ezb_zcl_custom_cluster_cmd_req(&command);
    esp_zigbee_lock_release();

    if (status != ESP_OK)
        ESP_LOGW(TAG, "Failed sending irrigation request result (status 0x%x)", status);
}

void ZigbeeController::set_zigbee_error_code(uint8_t error_code)
{
    if (instance_ == nullptr)
        return;

    esp_zigbee_lock_acquire(portMAX_DELAY);
    const ezb_zcl_status_t status = ezb_zcl_set_attr_value(
        static_cast<uint8_t>(FIRST_ENDPOINT + ZONE_COUNT),
        IRRIGATION_MEASUREMENTS_CLUSTER_ID,
        EZB_ZCL_CLUSTER_SERVER,
        ERROR_CODE_ATTRIBUTE_ID,
        EZB_ZCL_STD_MANUF_CODE,
        &error_code,
        false);
    esp_zigbee_lock_release();

    if (status != EZB_ZCL_STATUS_SUCCESS)
        ESP_LOGW(TAG, "Failed updating irrigation error (status 0x%02x)", status);
}

bool ZigbeeController::handle_zigbee_app_signal(const ezb_app_signal_t *signal)
{
    const ezb_app_signal_type_t signal_type = ezb_app_signal_get_type(signal);

    switch (signal_type)
    {
        case EZB_ZDO_SIGNAL_SKIP_STARTUP:
            ESP_LOGI(TAG, "Initializing Zigbee stack");
            ezb_bdb_start_top_level_commissioning(EZB_BDB_MODE_INITIALIZATION);
            xEventGroupSetBits(readiness_event_, ZIGBEE_READY_BIT);
            break;

        case EZB_BDB_SIGNAL_DEVICE_FIRST_START:
        case EZB_BDB_SIGNAL_DEVICE_REBOOT:
        {
            const auto status = *static_cast<const ezb_bdb_comm_status_t*>(ezb_app_signal_get_params(signal));
            if (status == EZB_BDB_STATUS_SUCCESS && ezb_bdb_is_factory_new())
            {
                ESP_LOGI(TAG, "Joining the Zigbee2MQTT network");
                ezb_bdb_start_top_level_commissioning(EZB_BDB_MODE_NETWORK_STEERING);
            }
            break;
        }

        case EZB_BDB_SIGNAL_STEERING:
        {
            const auto status = *static_cast<const ezb_bdb_comm_status_t*>(ezb_app_signal_get_params(signal));
            if (status == EZB_BDB_STATUS_SUCCESS)
                ESP_LOGI(TAG, "Joined Zigbee network");
            else
            {
                ESP_LOGW(TAG, "Network steering failed with status 0x%02x", status);
                xTimerStart(steering_retry_timer, 0);
            }
            break;
        }

        default:
            break;
    }

    return true;
}

esp_err_t ZigbeeController::create_zone_endpoints()
{
    ezb_af_device_desc_t device = ezb_af_create_device_desc();
    
    if (device == nullptr)
        return ESP_FAIL;

    for (uint8_t zone = 1; zone <= ZONE_COUNT; ++zone)
    {
        ezb_zcl_basic_cluster_server_config_t basic_config = {
            .zcl_version = EZB_ZCL_BASIC_ZCL_VERSION_DEFAULT_VALUE,
            .power_source = EZB_ZCL_BASIC_POWER_SOURCE_BATTERY,
        };

        ezb_zcl_identify_cluster_server_config_t identify_config = {
            .identify_time = EZB_ZCL_IDENTIFY_IDENTIFY_TIME_DEFAULT_VALUE,
        };

        ezb_zcl_on_off_cluster_server_config_t on_off_config = {.on_off = false};
        ezb_zcl_custom_cluster_config_t zone_measurements_config = {
            .cluster_id = IRRIGATION_ZONE_MEASUREMENTS_CLUSTER_ID,
            .init_func = nullptr,
            .deinit_func = nullptr,
        };

        ezb_zcl_cluster_desc_t basic = ezb_zcl_basic_create_cluster_desc(&basic_config, EZB_ZCL_CLUSTER_SERVER);
        ezb_zcl_cluster_desc_t identify = ezb_zcl_identify_create_cluster_desc(&identify_config, EZB_ZCL_CLUSTER_SERVER);
        ezb_zcl_cluster_desc_t on_off = ezb_zcl_on_off_create_cluster_desc(&on_off_config, EZB_ZCL_CLUSTER_SERVER);
        ezb_zcl_cluster_desc_t zone_measurements = ezb_zcl_custom_create_cluster_desc(
            &zone_measurements_config, EZB_ZCL_CLUSTER_SERVER);

        if (basic == nullptr || identify == nullptr || on_off == nullptr || zone_measurements == nullptr)
            return ESP_FAIL;

        ESP_ERROR_CHECK(ezb_zcl_basic_cluster_desc_add_attr(basic, EZB_ZCL_ATTR_BASIC_MANUFACTURER_NAME_ID, MANUFACTURER));
        ESP_ERROR_CHECK(ezb_zcl_basic_cluster_desc_add_attr(basic, EZB_ZCL_ATTR_BASIC_MODEL_IDENTIFIER_ID, MODEL));

        constexpr uint8_t READABLE_REPORTABLE = EZB_ZCL_ATTR_ACCESS_READ | EZB_ZCL_ATTR_ACCESS_REPORTING;
        ESP_ERROR_CHECK(ezb_zcl_custom_cluster_desc_add_attr(
            zone_measurements, ZONE_VOLUME_ATTRIBUTE_ID, EZB_ZCL_ATTR_TYPE_SINGLE, READABLE_REPORTABLE,
            &initial_zone_volume_l_[zone - 1]));

        const uint8_t endpoint_id = zone;
        const ezb_af_ep_config_t endpoint_config = {
            .ep_id = endpoint_id,
            .app_profile_id = EZB_AF_HA_PROFILE_ID,
            .app_device_id = EZB_ZHA_ON_OFF_OUTPUT_DEVICE_ID,
            .app_device_version = 0,
            .reserved = {},
        };

        ezb_af_ep_desc_t endpoint = ezb_af_create_endpoint_desc(&endpoint_config);
        
        if (endpoint == nullptr)
            return ESP_FAIL;

        ESP_ERROR_CHECK(ezb_af_endpoint_add_cluster_desc(endpoint, basic));
        ESP_ERROR_CHECK(ezb_af_endpoint_add_cluster_desc(endpoint, identify));
        ESP_ERROR_CHECK(ezb_af_endpoint_add_cluster_desc(endpoint, on_off));
        ESP_ERROR_CHECK(ezb_af_endpoint_add_cluster_desc(endpoint, zone_measurements));
        ESP_ERROR_CHECK(ezb_af_device_add_endpoint_desc(device, endpoint));
    }

    ezb_zcl_basic_cluster_server_config_t basic_config = {
        .zcl_version = EZB_ZCL_BASIC_ZCL_VERSION_DEFAULT_VALUE,
        .power_source = EZB_ZCL_BASIC_POWER_SOURCE_DEFAULT_VALUE,
    };
    ezb_zcl_identify_cluster_server_config_t identify_config = {
        .identify_time = EZB_ZCL_IDENTIFY_IDENTIFY_TIME_DEFAULT_VALUE,
    };
    ezb_zcl_custom_cluster_config_t measurements_config = {
        .cluster_id = IRRIGATION_MEASUREMENTS_CLUSTER_ID,
        .init_func = nullptr,
        .deinit_func = nullptr,
    };
    ezb_zcl_custom_cluster_config_t configuration_config = {
        .cluster_id = IRRIGATION_CONFIGURATION_CLUSTER_ID,
        .init_func = nullptr,
        .deinit_func = nullptr,
    };

    ezb_zcl_cluster_desc_t basic = ezb_zcl_basic_create_cluster_desc(&basic_config, EZB_ZCL_CLUSTER_SERVER);
    ezb_zcl_cluster_desc_t identify = ezb_zcl_identify_create_cluster_desc(&identify_config, EZB_ZCL_CLUSTER_SERVER);
    ezb_zcl_cluster_desc_t measurements = ezb_zcl_custom_create_cluster_desc(
        &measurements_config, EZB_ZCL_CLUSTER_SERVER);
    ezb_zcl_cluster_desc_t configuration = ezb_zcl_custom_create_cluster_desc(
        &configuration_config, EZB_ZCL_CLUSTER_SERVER);

    if (basic == nullptr || identify == nullptr || measurements == nullptr || configuration == nullptr)
        return ESP_FAIL;

    ESP_ERROR_CHECK(ezb_zcl_basic_cluster_desc_add_attr(basic, EZB_ZCL_ATTR_BASIC_MANUFACTURER_NAME_ID, MANUFACTURER));
    ESP_ERROR_CHECK(ezb_zcl_basic_cluster_desc_add_attr(basic, EZB_ZCL_ATTR_BASIC_MODEL_IDENTIFIER_ID, MODEL));

    constexpr uint8_t READABLE_REPORTABLE = EZB_ZCL_ATTR_ACCESS_READ | EZB_ZCL_ATTR_ACCESS_REPORTING;
    ESP_ERROR_CHECK(ezb_zcl_custom_cluster_desc_add_attr(
        measurements, FLOW_RATE_ATTRIBUTE_ID, EZB_ZCL_ATTR_TYPE_SINGLE, READABLE_REPORTABLE, &initial_flow_rate));
    ESP_ERROR_CHECK(ezb_zcl_custom_cluster_desc_add_attr(
        measurements, TOTAL_VOLUME_ATTRIBUTE_ID, EZB_ZCL_ATTR_TYPE_SINGLE, READABLE_REPORTABLE, &initial_total_volume_l));
    ESP_ERROR_CHECK(ezb_zcl_custom_cluster_desc_add_attr(
        measurements, ACTIVE_ZONE_ATTRIBUTE_ID, EZB_ZCL_ATTR_TYPE_ENUM8, READABLE_REPORTABLE, &initial_active_zone));
    ESP_ERROR_CHECK(ezb_zcl_custom_cluster_desc_add_attr(
        measurements, CONTROLLER_STATE_ATTRIBUTE_ID, EZB_ZCL_ATTR_TYPE_ENUM8, READABLE_REPORTABLE, &initial_controller_state));
    ESP_ERROR_CHECK(ezb_zcl_custom_cluster_desc_add_attr(
        measurements, ERROR_CODE_ATTRIBUTE_ID, EZB_ZCL_ATTR_TYPE_ENUM8, READABLE_REPORTABLE, &initial_error_code));
    constexpr uint8_t READABLE_WRITABLE = EZB_ZCL_ATTR_ACCESS_READ | EZB_ZCL_ATTR_ACCESS_WRITE;
    ESP_ERROR_CHECK(ezb_zcl_custom_cluster_desc_add_attr(
        configuration, ACTIVE_ZONE_COUNT_ATTRIBUTE_ID, EZB_ZCL_ATTR_TYPE_UINT8, READABLE_WRITABLE, &initial_active_zone_count));
    ESP_ERROR_CHECK(ezb_zcl_custom_cluster_desc_add_attr(
        configuration, FLOW_CHECK_DELAY_ATTRIBUTE_ID, EZB_ZCL_ATTR_TYPE_UINT8, READABLE_WRITABLE, &initial_flow_check_delay));
    ESP_ERROR_CHECK(ezb_zcl_custom_cluster_desc_add_attr(
        configuration, ERROR_RECOVERY_CLEAR_ATTRIBUTE_ID, EZB_ZCL_ATTR_TYPE_UINT8, READABLE_WRITABLE, &initial_error_recovery_clear));
    ESP_ERROR_CHECK(ezb_zcl_custom_cluster_desc_add_attr(
        configuration, MAX_WATERING_DURATION_ATTRIBUTE_ID, EZB_ZCL_ATTR_TYPE_UINT32, READABLE_WRITABLE, &initial_max_watering_duration));
    ESP_ERROR_CHECK(ezb_zcl_custom_cluster_desc_add_attr(
        configuration, MAX_WATERING_VOLUME_ATTRIBUTE_ID, EZB_ZCL_ATTR_TYPE_SINGLE, READABLE_WRITABLE, &initial_max_watering_volume));
    ESP_ERROR_CHECK(ezb_zcl_custom_cluster_desc_add_attr(
        configuration, ZERO_FLOW_THRESHOLD_ATTRIBUTE_ID, EZB_ZCL_ATTR_TYPE_SINGLE, READABLE_WRITABLE, &initial_zero_flow_threshold));
    ESP_ERROR_CHECK(ezb_zcl_custom_cluster_desc_add_attr(
        configuration, MIN_WATERING_FLOW_THRESHOLD_ATTRIBUTE_ID, EZB_ZCL_ATTR_TYPE_SINGLE, READABLE_WRITABLE, &initial_min_watering_flow_threshold));
    ESP_ERROR_CHECK(ezb_zcl_custom_cluster_desc_add_attr(
        configuration, FLOW_METER_PULSES_PER_LITER_ATTRIBUTE_ID, EZB_ZCL_ATTR_TYPE_UINT16, READABLE_WRITABLE, &initial_flow_meter_pulses_per_liter));

    const ezb_af_ep_config_t device_endpoint_config = {
        .ep_id = static_cast<uint8_t>(FIRST_ENDPOINT + ZONE_COUNT),
        .app_profile_id = EZB_AF_HA_PROFILE_ID,
        .app_device_id = EZB_ZHA_SIMPLE_SENSOR_DEVICE_ID,
        .app_device_version = 0,
        .reserved = {},
    };
    ezb_af_ep_desc_t device_endpoint = ezb_af_create_endpoint_desc(&device_endpoint_config);
    if (device_endpoint == nullptr)
        return ESP_FAIL;

    ESP_ERROR_CHECK(ezb_af_endpoint_add_cluster_desc(device_endpoint, basic));
    ESP_ERROR_CHECK(ezb_af_endpoint_add_cluster_desc(device_endpoint, identify));
    ESP_ERROR_CHECK(ezb_af_endpoint_add_cluster_desc(device_endpoint, measurements));
    ESP_ERROR_CHECK(ezb_af_endpoint_add_cluster_desc(device_endpoint, configuration));
    ESP_ERROR_CHECK(ezb_af_device_add_endpoint_desc(device, device_endpoint));

    const ezb_zcl_custom_cluster_handlers_t configuration_handlers = {
        .cluster_id = IRRIGATION_CONFIGURATION_CLUSTER_ID,
        .cluster_role = EZB_ZCL_CLUSTER_SERVER,
        .check_value_cb = check_configuration_attribute,
        .write_attr_cb = write_configuration_attribute,
        .cmd_disc_cb = nullptr,
        .process_cmd_cb = nullptr,
    };
    const ezb_zcl_custom_cluster_handlers_t measurements_handlers = {
        .cluster_id = IRRIGATION_MEASUREMENTS_CLUSTER_ID,
        .cluster_role = EZB_ZCL_CLUSTER_SERVER,
        .check_value_cb = nullptr,
        .write_attr_cb = nullptr,
        .cmd_disc_cb = nullptr,
        .process_cmd_cb = ZigbeeController::process_irrigation_command,
    };
    ESP_ERROR_CHECK(ezb_zcl_custom_cluster_handlers_register(&configuration_handlers));
    ESP_ERROR_CHECK(ezb_zcl_custom_cluster_handlers_register(&measurements_handlers));
    ezb_zcl_core_action_handler_register(zigbee_action_handler);
    ESP_ERROR_CHECK(ezb_af_device_desc_register(device));
    zigbee_endpoint_ready = true;
    return ESP_OK;
}

void ZigbeeController::handle_on_off_attribute(ezb_zcl_set_attr_value_message_t *message)
{
    if (message == nullptr)
        return;

    if (
        message->info.cluster_id != EZB_ZCL_CLUSTER_ID_ON_OFF ||
        message->in.attribute.id != EZB_ZCL_ATTR_ON_OFF_ON_OFF_ID ||
        message->info.status != EZB_ZCL_STATUS_SUCCESS)
    {
        message->out.result = EZB_ZCL_STATUS_INVALID_FIELD;
        return;
    }

    if (message->in.attribute.data.value == nullptr)
    {
        message->out.result = EZB_ZCL_STATUS_INVALID_TYPE;
        return;
    }

    const uint8_t endpoint = message->info.dst_ep;
    if (endpoint < FIRST_ENDPOINT || endpoint >= FIRST_ENDPOINT + ZONE_COUNT)
    {
        ESP_LOGW(TAG, "Rejecting command for invalid zone endpoint %u",
            static_cast<unsigned int>(endpoint));
        message->out.result = EZB_ZCL_STATUS_NOT_FOUND;
        return;
    }

    const uint8_t zone = endpoint;
    if (zone > config_.activeZoneCount())
    {
        ESP_LOGW(TAG, "Rejecting command for inactive zone %u (endpoint %u); Active zone count is %u.",
            static_cast<unsigned int>(zone),
            endpoint,
            config_.activeZoneCount());
        set_zigbee_zone_state(zone, false);
        message->out.result = EZB_ZCL_STATUS_ACTION_DENIED;
        return;
    }

    bool startWaterinng = *static_cast<const uint8_t*>(message->in.attribute.data.value) != 0;
    bool result;

    if (startWaterinng)
        result = commandConsumer_->request_start_watering(nullptr, zone);
    else
        result = commandConsumer_->request_stop_watering(zone);
    
    if (!result)
    {
        ESP_LOGE(TAG, "Rejecting zone %u command: irrigation request queue is full",
            static_cast<unsigned int>(zone));
        if (startWaterinng)
            set_zigbee_zone_state(zone, false);
        message->out.result = EZB_ZCL_STATUS_INSUFFICIENT_SPACE;
        return;
    }

    message->out.result = EZB_ZCL_STATUS_SUCCESS;
}

ezb_zcl_status_t ZigbeeController::process_irrigation_command(const ezb_zcl_cmd_hdr_t* header, const uint8_t* payload, uint16_t payload_length)
{
    if (instance_ == nullptr || header == nullptr || payload == nullptr)
        return EZB_ZCL_STATUS_INVALID_FIELD;

    ESP_LOGI(TAG, "Received irrigation command (cluster 0x%04x, cmd 0x%02x, payload length %u)",
        header->cluster_id, header->cmd_id, payload_length);

    if (header->cluster_id != IRRIGATION_MEASUREMENTS_CLUSTER_ID ||
        header->cmd_id != REQUEST_START_WATERING_COMMAND_ID)
    {
        return EZB_ZCL_STATUS_INVALID_FIELD;
    }

    constexpr uint16_t REQUEST_ID_LENGTH = 36;
    if (payload_length < REQUEST_ID_LENGTH + 4)
        return EZB_ZCL_STATUS_INVALID_FIELD;

    uint16_t request_id_offset = 0;
    if (payload[0] == REQUEST_ID_LENGTH)
        request_id_offset = 1;

    if (payload_length < request_id_offset + REQUEST_ID_LENGTH + 4)
        return EZB_ZCL_STATUS_INVALID_FIELD;

    Guid request_id = static_cast<Guid>(std::malloc(REQUEST_ID_LENGTH + 1));
    if (request_id == nullptr)
        return EZB_ZCL_STATUS_INSUFFICIENT_SPACE;

    std::memcpy(request_id, &payload[request_id_offset], REQUEST_ID_LENGTH);
    request_id[REQUEST_ID_LENGTH] = '\0';
    const uint8_t zone = payload[request_id_offset + REQUEST_ID_LENGTH];
    const uint8_t target_type = payload[request_id_offset + REQUEST_ID_LENGTH + 1];
    const uint16_t target_value =
        static_cast<uint16_t>(payload[request_id_offset + REQUEST_ID_LENGTH + 2]) |
        (static_cast<uint16_t>(payload[request_id_offset + REQUEST_ID_LENGTH + 3]) << 8);

    if (zone < 1 || zone > instance_->config_.activeZoneCount())
    {
        const IrrigationRequestResult request_result{
            request_id,
            zone,
            IrrigationRequestStatus::Rejected,
            IrrigationRequestRejectionReason::InactiveZone
        };
        instance_->on_request_result(request_result);
        return EZB_ZCL_STATUS_ACTION_DENIED;
    }

    bool result;
    ESP_LOGI(TAG, "Processing irrigation request: request_id=%s, zone=%u, target_type=%u, target_value=%u",
        request_id, zone, target_type, target_value);
    switch (target_type)
    {

        // Target type 0: No target specified, start watering indefinitely
        case 0:
            result = instance_->commandConsumer_->request_start_watering(request_id, zone);
            if (!result)
            {
                instance_->on_request_result({request_id, zone,
                    IrrigationRequestStatus::Rejected,
                    IrrigationRequestRejectionReason::QueueFull});
            }
            break;
        // Target type 1: Target specified by volume
        case 1:
            if (target_value == 0) {
                instance_->on_request_result({request_id, zone, IrrigationRequestStatus::Invalid,
                    IrrigationRequestRejectionReason::InvalidTarget});
                return EZB_ZCL_STATUS_INVALID_VALUE;
            }
            result = instance_->commandConsumer_->request_start_watering(request_id, zone, IrrigationTargetType::Volume, target_value);
            break;
        case 2:
            if (target_value == 0) {
                instance_->on_request_result({request_id, zone, IrrigationRequestStatus::Invalid,
                    IrrigationRequestRejectionReason::InvalidTarget});
                return EZB_ZCL_STATUS_INVALID_VALUE;
            }
            result = instance_->commandConsumer_->request_start_watering(request_id, zone, IrrigationTargetType::Duration, target_value);
            break;
        default:
            instance_->on_request_result({request_id, zone, IrrigationRequestStatus::Invalid,
                IrrigationRequestRejectionReason::InvalidTarget});
            return EZB_ZCL_STATUS_INVALID_VALUE;
    }

    return result ? EZB_ZCL_STATUS_SUCCESS : EZB_ZCL_STATUS_INSUFFICIENT_SPACE;
}

ZigbeeController* ZigbeeController::instance_ = nullptr;

ZigbeeController::ZigbeeController(GeneralConfig& config)
    : config_(config),
      initial_zone_volume_l_(ZONE_COUNT, 0.0f),
      readiness_event_(xEventGroupCreate())
{
    configASSERT(readiness_event_ != nullptr);
    zigbee_endpoint_ready = false;
    initial_active_zone = 0xFF;
    initial_controller_state = static_cast<uint8_t>(IrrigationControllerState::Unknown);
    initial_active_zone_count = config.activeZoneCount();
    initial_flow_check_delay = config.flowCheckDelaySeconds();
    initial_error_recovery_clear = config.errorRecoveryClearSeconds();
    initial_max_watering_duration = config.maxWateringDurationSeconds();
    initial_max_watering_volume = config.maxWateringVolumeLiters();
    initial_zero_flow_threshold = config.zeroFlowRateThreshold();
    initial_min_watering_flow_threshold = config.minWateringFlowRateThreshold();
    initial_flow_meter_pulses_per_liter = static_cast<uint16_t>(config.flowMeterPulsesPerLiter());
    instance_ = this;
}

void ZigbeeController::start()
{
    BaseType_t result = xTaskCreate(task_entry, "zigbee", 8192, this, 5, &taskHandle_);
    configASSERT(result == pdPASS);
}

void ZigbeeController::wait_until_ready()
{
    xEventGroupWaitBits(readiness_event_, ZIGBEE_READY_BIT, pdFALSE, pdTRUE, portMAX_DELAY);
}

void ZigbeeController::on_request_result(const IrrigationRequestResult& result)
{
    if (result.status == IrrigationRequestStatus::Accepted)
    {
        set_zigbee_zone_state(result.zone, true);
    }
    else
    {
        set_zigbee_zone_state(result.zone, false);
    }

    send_zigbee_request_result(result);

    if (result.status != IrrigationRequestStatus::Accepted)
    {
        std::free(result.request_id);
    }
}

void ZigbeeController::on_error(uint8_t error_code, uint8_t zone)
{
    set_zigbee_error_code(error_code);
}

void ZigbeeController::on_watering_started(uint8_t zone)
{
    set_zigbee_zone_state(zone, true);
}

void ZigbeeController::on_watering_finished(const WateringCycleResult& result)
{
    set_zigbee_zone_state(result.zone, false);
    send_zigbee_watering_finished(result);
    std::free(result.request_id);
}

void ZigbeeController::on_measurements_updated(const Measurements& measurements)
{
    float flow_rate = measurements.flow_rate;
    float total_volume_l = measurements.total_volume_l;

    esp_zigbee_lock_acquire(portMAX_DELAY);
    const struct
    {
        uint16_t id;
        void *value;
    } global_attributes[] = {
        {FLOW_RATE_ATTRIBUTE_ID, &flow_rate},
        {TOTAL_VOLUME_ATTRIBUTE_ID, &total_volume_l},
    };

    for (const auto& attribute : global_attributes)
    {
        const ezb_zcl_status_t status = ezb_zcl_set_attr_value(
            static_cast<uint8_t>(FIRST_ENDPOINT + ZONE_COUNT),
            IRRIGATION_MEASUREMENTS_CLUSTER_ID,
            EZB_ZCL_CLUSTER_SERVER,
            attribute.id,
            EZB_ZCL_STD_MANUF_CODE,
            attribute.value,
            false);

        if (status != EZB_ZCL_STATUS_SUCCESS)
            ESP_LOGW(TAG, "Failed updating device measurement 0x%04x (status 0x%02x)", attribute.id, status);
    }

    for (uint8_t zone = 1; zone <= ZONE_COUNT; ++zone)
    {
        const uint8_t endpoint = zone;
        float zone_volume_l = measurements.zone_volume_l[zone - 1];
        const ezb_zcl_status_t status = ezb_zcl_set_attr_value(
            endpoint,
            IRRIGATION_ZONE_MEASUREMENTS_CLUSTER_ID,
            EZB_ZCL_CLUSTER_SERVER,
            ZONE_VOLUME_ATTRIBUTE_ID,
            EZB_ZCL_STD_MANUF_CODE,
            &zone_volume_l,
            false);

        if (status != EZB_ZCL_STATUS_SUCCESS)
            ESP_LOGW(TAG, "Failed updating zone %u volume (status 0x%02x)", zone, status);
    }
    esp_zigbee_lock_release();
}

void ZigbeeController::on_state_changed(IrrigationControllerState new_state)
{
    initial_controller_state = static_cast<uint8_t>(new_state);

    if (instance_ == nullptr || !zigbee_endpoint_ready)
        return;

    esp_zigbee_lock_acquire(portMAX_DELAY);
    const ezb_zcl_status_t status = ezb_zcl_set_attr_value(
        static_cast<uint8_t>(FIRST_ENDPOINT + ZONE_COUNT),
        IRRIGATION_MEASUREMENTS_CLUSTER_ID,
        EZB_ZCL_CLUSTER_SERVER,
        CONTROLLER_STATE_ATTRIBUTE_ID,
        EZB_ZCL_STD_MANUF_CODE,
        &initial_controller_state,
        false);
    esp_zigbee_lock_release();

    if (status != EZB_ZCL_STATUS_SUCCESS)
        ESP_LOGW(TAG, "Failed updating irrigation controller state (status 0x%02x)", status);
}

void ZigbeeController::on_active_zone_changed(uint8_t zone)
{
    initial_active_zone = zone;

    if (instance_ == nullptr || !zigbee_endpoint_ready)
        return;

    esp_zigbee_lock_acquire(portMAX_DELAY);
    const ezb_zcl_status_t status = ezb_zcl_set_attr_value(
        static_cast<uint8_t>(FIRST_ENDPOINT + ZONE_COUNT),
        IRRIGATION_MEASUREMENTS_CLUSTER_ID,
        EZB_ZCL_CLUSTER_SERVER,
        ACTIVE_ZONE_ATTRIBUTE_ID,
        EZB_ZCL_STD_MANUF_CODE,
        &initial_active_zone,
        false);
    esp_zigbee_lock_release();

    if (status != EZB_ZCL_STATUS_SUCCESS)
        ESP_LOGW(TAG, "Failed updating active irrigation zone (status 0x%02x)", status);
}
