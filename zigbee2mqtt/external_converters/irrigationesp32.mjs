import {Zcl} from "zigbee-herdsman";
import * as m from "zigbee-herdsman-converters/lib/modernExtend";

const endpoints = {
    device: 7,
    zone_1: 1,
    zone_2: 2,
    zone_3: 3,
    zone_4: 4,
    zone_5: 5,
    zone_6: 6,
};

const zoneEndpoints = Object.keys(endpoints).filter((endpoint) => endpoint.startsWith("zone_"));

const irrigationErrors = {
    no_error: 0,
    water_flow_while_idle: 1,
    stop_requested_while_idle: 2,
    no_water_flow: 3,
    maximum_duration_exceeded: 4,
    maximum_volume_exceeded: 5,
    start_requested_while_watering: 6,
    stop_requested_for_inactive_zone: 7,
};

const irrigationStates = {
    unknown: 0,
    idle: 1,
    watering: 2,
    error: 3,
};

const activeZones = {
    empty: 255,
    zone_1: 1,
    zone_2: 2,
    zone_3: 3,
    zone_4: 4,
    zone_5: 5,
    zone_6: 6,
};

export default {
    zigbeeModel: ["IrrigationESP32"],
    model: "IrrigationESP32-6Z",
    vendor: "Open Irrigation",
    description: "Six-zone irrigation controller",
    fromZigbee: [
        {
            cluster: "irrigationMeasurements",
            type: ["commandRequestResult"],
            convert: (model, msg) => ({
                request_result: {
                    id: msg.data.requestId,
                    zone: msg.data.zone,
                    status: ["accepted", "rejected", "invalid"][msg.data.status] ?? "invalid",
                    rejection_reason: [
                        "none",
                        "queue_full",
                        "inactive_zone",
                        "invalid_target",
                        "error_state_active",
                        "stop_requested_while_idle",
                        "stop_requested_for_inactive_zone",
                        "start_requested_while_watering",
                    ][msg.data.rejectionReason] ?? "none",
                },
            }),
        },
        {
            cluster: "irrigationZoneMeasurements",
            type: ["commandWateringFinished"],
            convert: (model, msg) => ({
                action: "watering_finished",
                request_id: msg.data.requestId,
                zone: msg.data.zone,
                status: ["completed", "aborted"][msg.data.status] ?? "aborted",
                abort_reason: [
                    "none",
                    "water_flow_while_idle",
                    "no_water_flow",
                    "maximum_duration_exceeded",
                    "maximum_volume_exceeded",
                ][msg.data.abortReason] ?? "none",
                duration_min: msg.data.duration_min,
                volume_l: msg.data.volume_l,
            }),
        },
    ],
    toZigbee: [
        {
            key: ["request_watering"],
            convertSet: async (entity, key, value, meta) => {
                const request = typeof value === "object" && value !== null ? value : {};
                const requestId = request.id;
                const zone = request.zone ?? 1;
                //const targetType = request.target_type ?? request.targetType ?? "none";
                const targetType = String(
                    request.target_type ?? request.targetType ?? "none",
                ).trim().toLowerCase();
                const targetValue = Number(request.target_value ?? request.targetValue ?? 0);
                const targetTypes = {none: 0, volume: 1, time: 2};
                if (typeof requestId !== "string" || requestId.length !== 36) {
                    throw new Error("id must be a 36-character UUID or GUID");
                }
                if (!Number.isInteger(zone) || zone < 1 || zone > 6) {
                    throw new Error("zone must be an integer from 1 to 6");
                }
                if (!Number.isInteger(targetValue) || targetValue < 0 || targetValue > 65535) {
                    throw new Error("target_value must be an integer from 0 to 65535");
                }
                if (targetTypes[targetType] === undefined) {
                    throw new Error(
                        `target_type must be none, volume, or time; received ${JSON.stringify(targetType)} (${typeof targetType})`,
                    );
                }

                const endpoint = meta.device.getEndpoint(7);

                if (!endpoint) {
                    throw new Error("Irrigation controller endpoint 7 not found");
                }

                await endpoint.command(
                    "irrigationMeasurements",
                    "requestStartWatering",
                    {
                        requestId,
                        zone,
                        targetType: targetTypes[targetType],
                        targetValue,
                    },
                    {disableDefaultResponse: true},
                );
            },
        },
        {
            key: ["request_stop_watering"],
            convertSet: async (entity, key, value, meta) => {
                const request = typeof value === "object" && value !== null ? value : {};
                const requestId = request.id;
                const zone = request.zone ?? 1;
                if (typeof requestId !== "string" || requestId.length !== 36) {
                    throw new Error("id must be a 36-character UUID or GUID");
                }
                if (!Number.isInteger(zone) || zone < 1 || zone > 6) {
                    throw new Error("zone must be an integer from 1 to 6");
                }

                const endpoint = meta.device.getEndpoint(7);

                if (!endpoint) {
                    throw new Error("Irrigation controller endpoint 7 not found");
                }

                await endpoint.command(
                    "irrigationMeasurements",
                    "requestStopWatering",
                    {
                        requestId,
                        zone,
                    },
                    {disableDefaultResponse: true},
                );
            },
        },
    ],
    extend: [
        m.deviceEndpoints({endpoints}),
        m.onOff({endpointNames: zoneEndpoints, powerOnBehavior: false}),
        m.deviceAddCustomCluster("irrigationMeasurements", {
            name: "irrigationMeasurements",
            ID: 0xFC00,
            attributes: {
                flowRate: {name: "flowRate", ID: 0x0000, type: Zcl.DataType.SINGLE},
                totalVolumeL: {name: "totalVolumeL", ID: 0x0001, type: Zcl.DataType.SINGLE},
                activeZone: {name: "activeZone", ID: 0x0002, type: Zcl.DataType.ENUM8},
                controllerState: {name: "controllerState", ID: 0x0003, type: Zcl.DataType.ENUM8},
                errorCode: {name: "errorCode", ID: 0x0004, type: Zcl.DataType.ENUM8},
            },
            commands: {
                requestStartWatering: {
                    name: "requestStartWatering",
                    ID: 0x01,
                    parameters: [
                        {name: "requestId", type: Zcl.DataType.CHAR_STR},
                        {name: "zone", type: Zcl.DataType.UINT8},
                        {name: "targetType", type: Zcl.DataType.ENUM8},
                        {name: "targetValue", type: Zcl.DataType.UINT16},
                    ],
                },
                requestStopWatering: {
                    name: "requestStopWatering",
                    ID: 0x03,
                    parameters: [
                        {name: "requestId", type: Zcl.DataType.CHAR_STR},
                        {name: "zone", type: Zcl.DataType.UINT8},
                    ],
                },
            },
            commandsResponse: {
                requestResult: {
                    name: "requestResult",
                    ID: 0x02,
                    parameters: [
                        {name: "requestId", type: Zcl.DataType.CHAR_STR},
                        {name: "zone", type: Zcl.DataType.UINT8},
                        {name: "status", type: Zcl.DataType.ENUM8},
                        {name: "rejectionReason", type: Zcl.DataType.ENUM8},
                    ],
                },
            },
        }),
        m.deviceAddCustomCluster("irrigationZoneMeasurements", {
            name: "irrigationZoneMeasurements",
            ID: 0xFC01,
            attributes: {
                zoneVolumeL: {name: "zoneVolumeL", ID: 0x0002, type: Zcl.DataType.SINGLE},
            },
            commands: {},
            commandsResponse: {
                wateringFinished: {
                    name: "wateringFinished",
                    ID: 0x00,
                    parameters: [
                        {name: "requestId", type: Zcl.DataType.CHAR_STR},
                        {name: "zone", type: Zcl.DataType.UINT8},
                        {name: "status", type: Zcl.DataType.ENUM8},
                        {name: "abortReason", type: Zcl.DataType.ENUM8},
                        {name: "duration_min", type: Zcl.DataType.UINT16},
                        {name: "volume_l", type: Zcl.DataType.SINGLE_PREC},
                    ],
                },
            },
        }),
        m.deviceAddCustomCluster("irrigationConfiguration", {
            name: "irrigationConfiguration",
            ID: 0xFC02,
            attributes: {
                activeZoneCount: {name: "activeZoneCount", ID: 0x0000, type: Zcl.DataType.UINT8},
                flowCheckDelaySeconds: {name: "flowCheckDelaySeconds", ID: 0x0001, type: Zcl.DataType.UINT8},
                errorRecoveryClearSeconds: {name: "errorRecoveryClearSeconds", ID: 0x0002, type: Zcl.DataType.UINT8},
                maxWateringDurationSeconds: {name: "maxWateringDurationSeconds", ID: 0x0003, type: Zcl.DataType.UINT32},
                maxWateringVolumeL: {name: "maxWateringVolumeL", ID: 0x0004, type: Zcl.DataType.SINGLE},
                zeroFlowRateThreshold: {name: "zeroFlowRateThreshold", ID: 0x0005, type: Zcl.DataType.SINGLE},
                minWateringFlowRateThreshold: {name: "minWateringFlowRateThreshold", ID: 0x0006, type: Zcl.DataType.SINGLE},
                flowMeterPulsesPerLiter: {name: "flowMeterPulsesPerLiter", ID: 0x0007, type: Zcl.DataType.SINGLE},
            },
            commands: {},
            commandsResponse: {},
        }),
        m.numeric({
            name: "flow_rate",
            cluster: "irrigationMeasurements",
            attribute: "flowRate",
            description: "Current water flow rate",
            unit: "L/min",
            access: "STATE_GET",
        }),
        m.numeric({
            name: "total_volume_l",
            cluster: "irrigationMeasurements",
            attribute: "totalVolumeL",
            description: "Total water volume across all zones",
            unit: "L",
            access: "STATE_GET",
        }),
        m.numeric({
            name: "zone_volume_l",
            cluster: "irrigationZoneMeasurements",
            attribute: "zoneVolumeL",
            description: "Cumulative water volume for this zone",
            unit: "L",
            access: "STATE_GET",
            endpointNames: zoneEndpoints,
        }),
        m.enumLookup({
            name: "irrigation_error",
            cluster: "irrigationMeasurements",
            attribute: "errorCode",
            description: "Most recent irrigation error",
            lookup: irrigationErrors,
            access: "STATE_GET",
        }),
        m.enumLookup({
            name: "irrigation_state",
            cluster: "irrigationMeasurements",
            attribute: "controllerState",
            description: "Current irrigation controller state",
            lookup: irrigationStates,
            access: "STATE_GET",
        }),
        m.enumLookup({
            name: "active_zone",
            cluster: "irrigationMeasurements",
            attribute: "activeZone",
            description: "Currently active irrigation zone",
            lookup: activeZones,
            access: "STATE_GET",
        }),
        m.numeric({
            name: "active_zone_count",
            cluster: "irrigationConfiguration",
            attribute: {ID: 0x0000, type: Zcl.DataType.UINT8},
            description: "Number of active irrigation zones",
            access: "ALL",
            endpointNames: ["device"],
            valueMin: 1,
            valueMax: 6,
        }),
        m.numeric({
            name: "flow_check_delay",
            cluster: "irrigationConfiguration",
            attribute: {ID: 0x0001, type: Zcl.DataType.UINT8},
            description: "Seconds before checking flow after a state change",
            unit: "s",
            access: "ALL",
            endpointNames: ["device"],
        }),
        m.numeric({
            name: "error_recovery_clear_delay",
            cluster: "irrigationConfiguration",
            attribute: {ID: 0x0002, type: Zcl.DataType.UINT8},
            description: "Seconds below the idle threshold before clearing an error",
            unit: "s",
            access: "ALL",
            endpointNames: ["device"],
        }),
        m.numeric({
            name: "max_watering_duration",
            cluster: "irrigationConfiguration",
            attribute: {ID: 0x0003, type: Zcl.DataType.UINT32},
            description: "Maximum watering cycle duration",
            unit: "s",
            access: "ALL",
            endpointNames: ["device"],
        }),
        m.numeric({
            name: "max_watering_volume",
            cluster: "irrigationConfiguration",
            attribute: {ID: 0x0004, type: Zcl.DataType.SINGLE},
            description: "Maximum watering cycle volume",
            unit: "L",
            access: "ALL",
            endpointNames: ["device"],
        }),
        m.numeric({
            name: "zero_flow_rate_threshold",
            cluster: "irrigationConfiguration",
            attribute: {ID: 0x0005, type: Zcl.DataType.SINGLE},
            description: "Flow rate below which flow is considered zero",
            unit: "L/min",
            access: "ALL",
            endpointNames: ["device"],
            precision: 3,
            valueStep: 0.001,
        }),
        m.numeric({
            name: "min_watering_flow_rate_threshold",
            cluster: "irrigationConfiguration",
            attribute: {ID: 0x0006, type: Zcl.DataType.SINGLE},
            description: "Minimum effective watering flow rate",
            unit: "L/min",
            access: "ALL",
            endpointNames: ["device"],
            precision: 3,
            valueStep: 0.001,
        }),
        m.numeric({
            name: "flow_meter_pulses_per_liter",
            cluster: "irrigationConfiguration",
            attribute: {ID: 0x0007, type: Zcl.DataType.UINT16},
            description: "Flow meter pulses generated per liter",
            access: "ALL",
            endpointNames: ["device"],
            valueMin: 1,
            valueStep: 1,
        }),
    ],
};