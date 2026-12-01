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

    FlowMeter meter(HardwareConfig::FLOW_METER_PIN);
    WaterUsage water_usage;
    IrrigationController irrigation_controller(meter, water_usage);
    ZigbeeController zigbee_controller(irrigation_controller);

    //ESP_ERROR_CHECK(gpio_isr_handler_add(HardwareConfig::FLOW_METER_PIN, FlowMeter::isrHandler, &meter));

    irrigation_controller.start();
    zigbee_controller.start();
}