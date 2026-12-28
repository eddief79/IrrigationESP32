#pragma once
#include "ezbee/af.h"
#include "ezbee/zha.h"
#include "ezbee/zcl/cluster/basic_desc.h"
#include "ezbee/zcl/cluster/identify_desc.h"
#include "ezbee/zcl/cluster/on_off_desc.h"
#include "ezbee/zcl/zcl_common.h"
#include "esp_zigbee.h"
#include "freertos/event_groups.h"
#include "IrrigationController/Interfaces/IrrigationEventListener.h"
#include <vector>
#include "freertos/queue.h"

class IrrigationCommandConsumer;
class IrrigationStateProvider;
class GeneralConfig;

class ZigbeeController : public IrrigationEventListener
{
    private:
        static ZigbeeController* instance_;
        GeneralConfig& config_;
        IrrigationCommandConsumer* commandConsumer_;
        std::vector<float> initial_zone_volume_l_;
        TaskHandle_t taskHandle_;   
        TimerHandle_t steering_retry_timer = nullptr;
        EventGroupHandle_t readiness_event_;
        static void task_entry(void *pvParameters);
        static void retry_network_steering(TimerHandle_t);
        static bool zigbee_app_signal_handler(const ezb_app_signal_t* signal);
        static void zigbee_action_handler(ezb_zcl_core_action_callback_id_t callback_id, void* message);
        static void set_zigbee_zone_state(uint8_t zone, bool on);
        static void send_zigbee_cycle_completed(uint8_t zone, uint32_t duration_s, float volume_l);
        static void send_zigbee_request_result(const IrrigationRequestResult& result);
        static void set_zigbee_error_code(uint8_t error_code);
        static ezb_zcl_status_t check_configuration_attribute(uint16_t attr_id, uint8_t ep_id, void* value);
        static void write_configuration_attribute(uint8_t ep_id, uint16_t attr_id, void* new_value, uint16_t manuf_code);
        static ezb_zcl_status_t process_irrigation_command(const ezb_zcl_cmd_hdr_t* header, const uint8_t* payload, uint16_t payload_length);
        void handle_on_off_attribute(ezb_zcl_set_attr_value_message_t* message);
        void initialize_zigbee();
        bool handle_zigbee_app_signal(const ezb_app_signal_t* signal);
        esp_err_t create_zone_endpoints();
        
    public:
        ZigbeeController(GeneralConfig& config);
        void set_command_consumer(IrrigationCommandConsumer* consumer);
        void start();
        void wait_until_ready();
        void on_request_rejected(const IrrigationRequest& request) override;
        void on_request_result(const IrrigationRequestResult& result) override;
        void on_error(uint8_t error_code, uint8_t zone) override;
        void on_watering_started(uint8_t zone) override;
        void on_watering_completed(uint8_t zone, float volume, uint32_t duration_s) override;
        void on_measurements_updated(const Measurements& measurements) override;
        void on_state_changed(IrrigationControllerState new_state) override;
        void on_active_zone_changed(uint8_t zone) override;
};