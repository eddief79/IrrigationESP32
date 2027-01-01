#pragma once
#include "cstdint"
#include "queue"
#include "Valve.h"
#include "IrrigationController/Interfaces/IrrigationRequest.h"
#include "IrrigationController/Interfaces/IrrigationEventListener.h"
#include "IrrigationController/Interfaces/IrrigationCommandConsumer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "vector"

class StateBase;
class FlowMeter;
class WaterUsage;
class GeneralConfig;

class IrrigationController : public IrrigationCommandConsumer
{
    private:        
        const GeneralConfig& config_;
        FlowMeter& flowMeter_;
        WaterUsage& waterUsage_;
        IrrigationEventListener* eventListener_ = nullptr;
        
        StateBase *state_;
        std::vector<Valve> valves_;
        QueueHandle_t requestQueue_;

        bool initialized_ = false;
        IrrigationControllerState indicatedState_ = IrrigationControllerState::Unknown;
        uint8_t indicatedActiveZone_ = 0xFF;
        IrrigationTargetType target_type_;
        Guid request_id_ = nullptr;
        uint16_t target_value_;
        uint64_t waterUsedDelta_ml_ = 0;
        int64_t wateringStartTimeUs_ = 0;
        void configure_valves();
        
    public:
        IrrigationController(const GeneralConfig& config, FlowMeter& flowMeter, WaterUsage& waterUsage);
        void initialize();
        void start();
        void transition_to(StateBase *state);
        void set_state(IrrigationControllerState state);
        void set_indicated_active_zone(uint8_t zone);
        void set_target(Guid request_id, IrrigationTargetType target_type, uint16_t target_value);
        void reset_target();
        IrrigationTargetType get_target_type() const;
        uint16_t get_target_value() const;
        Guid get_request_id() const;
        void update();

        void open_valve(uint8_t zone);
        void close_valve(uint8_t zone);
        void close_all_valves();

        bool request_start_watering(Guid request_id, uint8_t zone);
        bool request_start_watering(Guid request_id, uint8_t zone, IrrigationTargetType target_type, uint16_t target_value);
        bool request_stop_watering(Guid request_id, uint8_t zone);
        std::optional<IrrigationRequest> get_next_request();

        void set_event_listener(IrrigationEventListener* listener);
        IrrigationEventListener* get_event_listener();
        const GeneralConfig& get_config();
        FlowMeter& get_flow_meter();
        WaterUsage& get_water_usage();

        uint64_t get_water_used_delta();
        void start_watering_timer();
        uint64_t get_current_cycle_elapsed_seconds() const;
        ~IrrigationController();
};
