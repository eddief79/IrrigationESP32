#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "HardwareConfig.h"
#include "FlowMeter.h"
#include "IrrigationController/IrrigationController.h"
#include "Zigbee/ZigbeeController.h"
#include "WaterUsage.h"

extern "C" void app_main()
{    
    esp_err_t err = nvs_flash_init();

    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }
    else
    {
        ESP_ERROR_CHECK(err);
    }
    
    ESP_ERROR_CHECK(gpio_install_isr_service(ESP_INTR_FLAG_IRAM));

    static GeneralConfig config;
    config.load_config();
    static FlowMeter meter(HardwareConfig::FLOW_METER_PIN, config);
    static WaterUsage water_usage(config);
    static IrrigationController irrigation_controller(config, meter, water_usage);
    static ZigbeeController zigbee_controller(config);

    irrigation_controller.set_event_listener(&zigbee_controller);
    zigbee_controller.set_command_consumer(&irrigation_controller);

    //ESP_ERROR_CHECK(gpio_isr_handler_add(HardwareConfig::FLOW_METER_PIN, FlowMeter::isrHandler, &meter));

    irrigation_controller.initialize();
    zigbee_controller.start();
    zigbee_controller.wait_until_ready();
    irrigation_controller.start();
}