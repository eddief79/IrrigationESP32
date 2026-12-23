#pragma once
#include "cstdint"
#include "queue"
#include "Valve.h"
#include "IrrigationController/IrrigationRequest.h"
#include "IrrigationController/IrrigationEventListener.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "vector"

class StateBase;
class FlowMeter;
class WaterUsage;
class GeneralConfig;

class IrrigationController
{
    private:        
        const GeneralConfig& config_;
        FlowMeter& flowMeter_;
        WaterUsage& waterUsage_;
        StateBase *state_;
        IrrigationEventListener* eventListener_ = nullptr;
        std::vector<Valve> valves_;
        QueueHandle_t requestQueue_;
        bool initialized_ = false;
        uint64_t waterUsedDelta_ml_ = 0;
        int64_t wateringStartTimeUs_ = 0;
        void configure_valves();
        
    public:
        IrrigationController(const GeneralConfig& config, FlowMeter& flowMeter, WaterUsage& waterUsage);
        void initialize();
        void start();
        void transition_to(StateBase *state);
        void update();

        void open_valve(uint8_t zone);
        void close_valve(uint8_t zone);
        void close_all_valves();

        bool request_start_watering(uint8_t zone);
        bool request_stop_watering(uint8_t zone);
        std::optional<IrrigationRequest> get_next_request();

        void set_event_listener(IrrigationEventListener* listener);
        IrrigationEventListener* get_event_listener();
        const GeneralConfig& get_config();
        FlowMeter& get_flow_meter();
        WaterUsage& get_water_usage();

        uint64_t get_water_used_delta();
        void start_watering_timer();
        uint64_t get_watering_elapsed_seconds() const;
        ~IrrigationController();
};
