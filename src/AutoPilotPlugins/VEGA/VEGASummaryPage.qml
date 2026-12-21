import QtQuick
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls

VEGAPageShell {
    id: root
    objectName: "vegaSummary_root"

    signal navigateToSection(string sectionId)

    property var activeVehicle: null
    property var capabilities: null
    property var telemetry: null
    property var parameterController: null

    property bool _prearmExpanded: false

    readonly property bool _hasCaps: root.capabilities !== null
    readonly property bool _hasTelemetry: root.telemetry !== null
    readonly property bool _linkLive: root._hasTelemetry && root.telemetry.linkActive && !root.telemetry.telemetryStale
    readonly property bool _hbLive: root._linkLive && root.telemetry.heartbeatFresh
    readonly property var _controller: root.parameterController
                                         ? root.parameterController
                                         : (root.activeVehicle && root.activeVehicle.autopilotPlugin
                                                ? root.activeVehicle.autopilotPlugin.parameterController
                                                : null)
    readonly property bool _paramsLoaded: root._controller !== null &&
                                          root._controller.readState === VEGAParameterController.ReadState.Loaded
    readonly property bool _prearmBlocked: (root._hasCaps && root.capabilities.prearmCheckBlocked) ||
                                           (root._hbLive && root.telemetry.prearmMaskValid &&
                                            root.telemetry.prearmMask !== 0)
    readonly property var _unlockEntry: root._controller ? root._controller.entryForName("FLIGHT_UNLOCK") : null
    readonly property var _motorEnableEntry: root._controller ? root._controller.entryForName("MOTOR_ENABLE") : null
    readonly property bool _flightUnlocked: root._unlockEntry !== null && root._unlockEntry.presentOnVehicle &&
                                            root._unlockEntry.confirmedValue !== 0
    readonly property bool _motorEnabled: root._motorEnableEntry !== null && root._motorEnableEntry.presentOnVehicle &&
                                          root._motorEnableEntry.confirmedValue !== 0
    readonly property bool _canNormalArm: root._hbLive && root.telemetry && !root.telemetry.armed &&
                                          root.telemetry.prearmMaskValid && root.telemetry.prearmMask === 0 &&
                                          root._flightUnlocked && root._motorEnabled
    readonly property var _prearmBlockers: (root._hbLive && root.telemetry.prearmMaskValid)
                                               ? root.telemetry.prearmBlockers
                                               : []
    readonly property string _prearmMaskHex: (root._hbLive && root.telemetry.prearmMaskValid)
                                                 ? "0x" + root.telemetry.prearmMask.toString(16).toUpperCase().padStart(4, "0")
                                                 : ""
    readonly property string _readinessState: {
        if (!root._hasTelemetry || !root.telemetry.linkActive) {
            return "Disconnected"
        }
        if (root.telemetry.telemetryStale || !root.telemetry.heartbeatFresh) {
            return "Telemetry unavailable"
        }
        if (!root.telemetry.sysStatusValid || !root.telemetry.prearmMaskValid || !root._paramsLoaded) {
            return "Initializing"
        }
        if ((root.telemetry.sysHealthValid && root.telemetry.sysHealthCode >= 1) || root._prearmBlocked) {
            return "Not ready"
        }
        if (!root.telemetry.sysHealthValid) {
            return "Initializing"
        }
        if (root._controller && (root._controller.calVolatile || root._controller.storageFallbackActive ||
                                 root._controller.hasRebootRequired || root.telemetry.prearmRebootRequired)) {
            return "Not ready"
        }
        if (!root._motorEnabled || !root._flightUnlocked) {
            return "Ready for bench checks"
        }
        return "Ready according to available pre-arm checks"
    }
    readonly property string _readinessDetail: {
        if (!root._hasTelemetry || !root.telemetry.linkActive) {
            return qsTr("No active MAVLink connection to the flight controller.")
        }
        if (root.telemetry.telemetryStale) {
            return qsTr("All telemetry timed out — reconnect or verify USB/serial stream.")
        }
        if (!root.telemetry.heartbeatFresh) {
            return qsTr("HEARTBEAT #0 is stale (other messages do not keep heartbeat alive).")
        }
        if (root._readinessState === "Initializing") {
            const missing = []
            if (!root.telemetry.sysStatusValid) {
                missing.push(qsTr("SYS_STATUS"))
            }
            if (!root.telemetry.prearmMaskValid) {
                missing.push(qsTr("PREARM_MSK (#252)"))
            }
            if (!root.telemetry.sysHealthValid) {
                missing.push(qsTr("SYS_HLTH"))
            }
            if (!root._paramsLoaded) {
                missing.push(qsTr("parameters"))
            }
            return qsTr("Awaiting live data: %1.").arg(missing.join(", "))
        }
        if (root.telemetry.sysHealthValid && root.telemetry.sysHealthCode >= 2) {
            return qsTr("Firmware SYS_HLTH reports Critical — resolve faults before arming.")
        }
        if (root._prearmBlocked) {
            return root.telemetry.prearmMaskValid
                       ? qsTr("PREARM_MSK %1 has %2 active blocker(s).").arg(root._prearmMaskHex).arg(root._prearmBlockers.length)
                       : qsTr("SYS_STATUS reports pre-arm checks failing.")
        }
        if (root.telemetry.sysHealthValid && root.telemetry.sysHealthCode === 1) {
            return qsTr("Firmware SYS_HLTH reports Warning — inspect diagnostics.")
        }
        if (root._controller && root._controller.calVolatile) {
            return qsTr("CAL_VOLATILE=1 — parameter changes reset on reboot.")
        }
        if (root._controller && root._controller.storageFallbackActive) {
            return qsTr("U5 NOR flash fallback active — save valid parameters to flash.")
        }
        if ((root._controller && root._controller.hasRebootRequired) || root.telemetry.prearmRebootRequired) {
            return qsTr("Frame or orientation changed in RAM — save to flash and reboot.")
        }
        if (root._readinessState === "Ready for bench checks") {
            return qsTr("Safety interlock active (FLIGHT_UNLOCK=0 or MOTOR_ENABLE=0).")
        }
        return qsTr("Not verified flight-ready: physical hardware, RC, prop clearance, and firmware mode execution require separate verification.")
    }
    readonly property color _readinessColor: {
        switch (root._readinessState) {
        case "Ready according to available pre-arm checks":
            return VEGATheme.statusHealthy
        case "Ready for bench checks":
        case "Initializing":
            return VEGATheme.statusInfo
        case "Not ready":
            return (root._hasTelemetry && root.telemetry.sysHealthValid && root.telemetry.sysHealthCode >= 2)
                       ? VEGATheme.statusFault
                       : VEGATheme.statusWarning
        case "Telemetry unavailable":
            return VEGATheme.statusWarning
        default:
            return VEGATheme.statusNeutral
        }
    }
    readonly property string _systemHealthSummaryValue: {
        if (!root._hasTelemetry || !root.telemetry.linkActive) {
            return qsTr("Disconnected")
        }
        if (root.telemetry.telemetryStale) {
            return qsTr("Telemetry Stale")
        }
        if (!root.telemetry.heartbeatFresh) {
            return qsTr("Unavailable (HEARTBEAT stale)")
        }
        if (root.telemetry.sysHealthValid && root.telemetry.sysHealthCode >= 2) {
            return qsTr("Critical · %1").arg(root.telemetry.sysHealthLabel)
        }
        if (root.telemetry.sysHealthValid && root.telemetry.sysHealthCode === 1) {
            return root._prearmBlocked ? qsTr("Warning · Pre-Arm Blocked") : qsTr("Warning")
        }
        if (root._prearmBlocked) {
            return qsTr("Standby · Pre-Arm Blocked")
        }
        if (root.telemetry.sysHealthValid) {
            return root.telemetry.prearmMaskValid
                       ? root.telemetry.sysHealthLabel
                       : qsTr("%1 · Awaiting PREARM_MSK").arg(root.telemetry.sysHealthLabel)
        }
        return root.telemetry.systemStatusLabel !== "" && root.telemetry.systemStatusLabel !== "Unknown"
                   ? qsTr("%1 · Awaiting SYS_HLTH").arg(root.telemetry.systemStatusLabel)
                   : qsTr("Awaiting SYS_HLTH")
    }
    readonly property color _systemHealthSummaryColor: {
        if (!root._hasTelemetry || !root.telemetry.linkActive) {
            return VEGATheme.statusNeutral
        }
        if (root.telemetry.telemetryStale || !root.telemetry.heartbeatFresh) {
            return VEGATheme.statusWarning
        }
        if (root.telemetry.sysHealthValid && root.telemetry.sysHealthCode >= 2) {
            return VEGATheme.statusFault
        }
        if (root._prearmBlocked || (root.telemetry.sysHealthValid && root.telemetry.sysHealthCode === 1)) {
            return VEGATheme.statusWarning
        }
        if (root.telemetry.sysHealthValid && root.telemetry.sysHealthCode === 0 &&
                root.telemetry.prearmMaskValid && root.telemetry.prearmMask === 0) {
            return VEGATheme.statusHealthy
        }
        return VEGATheme.statusInfo
    }
    readonly property bool _twoColSummary: root.width >= VEGATheme.twoColBreakpoint
    readonly property bool _twoColHardware: root.width >= VEGATheme.subgridBreakpoint
    readonly property real _summaryLabelWidth: Math.round(ScreenTools.defaultFontPixelWidth * 20)
    readonly property string _gnssDisplayValue: {
        if (root._hasTelemetry && root.telemetry.gnssTelemetryValid) {
            return root.telemetry.gnssSatellites >= 0
                       ? qsTr("%1 · %2 sats").arg(root.telemetry.gnssFixLabel).arg(root.telemetry.gnssSatellites)
                       : root.telemetry.gnssFixLabel
        }
        if (root._hasCaps && (root.capabilities.gnssState === VEGACapabilityModel.Available ||
                              root.capabilities.gnssState === VEGACapabilityModel.Connected)) {
            return root.capabilities.gnssSatelliteCount >= 0
                       ? qsTr("%1 · %2 sats").arg(root.capabilities.gnssFixLabel).arg(root.capabilities.gnssSatelliteCount)
                       : root.capabilities.gnssFixLabel
        }
        return ""
    }

    readonly property var _subsystemRows: [
        {
            label: qsTr("IMU"),
            value: "",
            detail: root._hasCaps ? root.capabilities.imuDetail : qsTr("Awaiting SYS_STATUS sensor bitmask"),
            state: root._hasCaps ? root.capabilities.imuState : VEGACapabilityModel.Unknown
        },
        {
            label: qsTr("Barometer"),
            value: "",
            detail: root._hasCaps ? root.capabilities.baroDetail : qsTr("Awaiting SYS_STATUS sensor bitmask"),
            state: root._hasCaps ? root.capabilities.baroState : VEGACapabilityModel.Unknown
        },
        {
            label: qsTr("GNSS"),
            value: root._gnssDisplayValue,
            detail: root._hasCaps ? root.capabilities.gnssDetail : qsTr("Awaiting SYS_STATUS and GPS_RAW_INT"),
            state: root._hasCaps ? root.capabilities.gnssState : VEGACapabilityModel.Unknown
        },
        {
            label: qsTr("Magnetometer"),
            value: "",
            detail: root._hasCaps ? root.capabilities.magDetail : qsTr("Awaiting SYS_STATUS and MAG_SUPPORTED"),
            state: root._hasCaps ? root.capabilities.magState : VEGACapabilityModel.Unknown
        },
        {
            label: qsTr("Battery telemetry"),
            value: "",
            detail: root._hasCaps ? root.capabilities.batteryDetail : qsTr("Awaiting SYS_STATUS battery telemetry"),
            state: root._hasCaps ? root.capabilities.batteryState : VEGACapabilityModel.Unknown
        },
        {
            label: qsTr("RC input"),
            value: "",
            detail: root._hasCaps ? root.capabilities.rcDetail : qsTr("Awaiting RC_CHANNELS telemetry"),
            state: root._hasCaps ? root.capabilities.rcState : VEGACapabilityModel.Unknown
        },
        {
            label: qsTr("Motor output"),
            value: "",
            detail: root._hasCaps ? root.capabilities.motorOutputDetail : qsTr("No motor outputs or PWM/ESC mixer path"),
            state: root._hasCaps ? root.capabilities.motorOutputState : VEGACapabilityModel.Unknown
        },
        {
            label: qsTr("Arming"),
            value: "",
            detail: root._hasCaps
                        ? root.capabilities.armingDetail
                        : qsTr("Arming and ESC outputs are locked off in this bench build (RAM-only firmware)."),
            state: root._hasCaps ? root.capabilities.armingState : VEGACapabilityModel.Unknown
        },
        {
            label: qsTr("Mission"),
            value: "",
            detail: root._hasCaps ? root.capabilities.missionDetail : qsTr("Awaiting AUTOPILOT_VERSION capabilities"),
            state: root._hasCaps ? root.capabilities.missionState : VEGACapabilityModel.Unknown
        },
        {
            label: qsTr("PID / rate tuning"),
            value: "",
            detail: root._hasCaps ? root.capabilities.tuningDetail : qsTr("Tuning parameters not exposed by firmware"),
            state: root._hasCaps ? root.capabilities.tuningState : VEGACapabilityModel.Unknown
        }
    ]

    VEGAPageHeader {
        Layout.fillWidth: true
        title: qsTr("Vehicle Setup Summary")
        description: qsTr("Firmware identity, live telemetry, and confirmed subsystem capabilities.")
    }

    VEGAPhaseNoticeBanner {
        Layout.fillWidth: true
        severity: (root._controller && !root._controller.calVolatile &&
                   !root._controller.hasRebootRequired &&
                   !(root._hasTelemetry && root.telemetry.prearmRebootRequired) &&
                   !root._controller.storageFallbackActive)
                      ? "healthy"
                      : "warning"
        title: (root._controller && !root._controller.calVolatile)
                   ? ((root._controller.hasRebootRequired || (root._hasTelemetry && root.telemetry.prearmRebootRequired))
                          ? qsTr("Flash persistence active · Reboot required")
                          : qsTr("A/B NOR flash persistence active"))
                   : qsTr("RAM-only / storage fallback configuration")
        message: (root._controller && !root._controller.calVolatile)
                     ? qsTr("Parameter changes apply in active RAM first; click Save Parameters to Flash (MAV_CMD_PREFLIGHT_STORAGE) to persist across reboot. Arming requires FLIGHT_UNLOCK = 1, MOTOR_ENABLE = 1, and PREARM_MSK = 0x0000.")
                     : qsTr("U5 flash storage unavailable or fallback active. Parameter changes and missions reset on reboot until flash is committed.")
    }

    VEGACard {
        objectName: "vegaSummary_readinessCard"
        Layout.fillWidth: true
        title: qsTr("Overall Readiness")
        subtitle: qsTr("Derived strictly from live HEARTBEAT, SYS_STATUS, SYS_HLTH, PREARM_MSK, and parameter state")

        VEGAKeyValueRow {
            label: qsTr("Readiness state")
            valueObjectName: "vegaSummary_readinessValue"
            value: root._readinessState
            valueColor: root._readinessColor
            detail: root._readinessDetail
            labelColumnWidth: root._summaryLabelWidth
            showDivider: false
        }
    }

    GridLayout {
        Layout.fillWidth: true
        columns: root._twoColSummary ? 2 : 1
        columnSpacing: VEGATheme.gridGap
        rowSpacing: VEGATheme.sectionSpacing

        VEGACard {
            objectName: "vegaSummary_identityCard"
            Layout.fillWidth: true
            Layout.fillHeight: root._twoColSummary
            Layout.alignment: Qt.AlignTop
            title: qsTr("Vehicle & Connection Identity")
            subtitle: qsTr("AUTOPILOT_VERSION identity, MAVLink IDs, and independent HEARTBEAT freshness")

            VEGAKeyValueRow {
                label: qsTr("Platform")
                valueObjectName: "vegaSummary_platformValue"
                value: !root.activeVehicle
                           ? qsTr("Disconnected")
                           : (root.activeVehicle.vegaFirmware ? qsTr("VEGA ARIES") : qsTr("Unconfirmed"))
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("Vehicle type")
                value: root._hasCaps ? root.capabilities.vehicleTypeLabel : qsTr("Unknown")
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("Firmware")
                value: root._hasCaps
                           ? qsTr("%1 · v%2").arg(root.capabilities.firmwareIdentityString).arg(root.capabilities.firmwareVersionString)
                           : qsTr("Unknown")
                detail: root._hasCaps ? root.capabilities.autopilotTypeLabel : ""
                showStatus: root._hasCaps
                statusState: (root.activeVehicle && root.activeVehicle.vegaFirmware)
                                 ? VEGACapabilityModel.Connected
                                 : VEGACapabilityModel.NotYetVerified
                statusLabel: (root.activeVehicle && root.activeVehicle.vegaFirmware)
                                 ? qsTr("Compatible")
                                 : qsTr("Unverified")
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("Board identity")
                valueObjectName: "vegaSummary_boardIdValue"
                value: qsTr("Not provided by firmware")
                detail: qsTr("AUTOPILOT_VERSION sends uid=0, vendor_id=0, product_id=0")
                valueColor: VEGATheme.statusNeutral
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("MAVLink System / Comp ID")
                valueObjectName: "vegaSummary_mavIdsValue"
                value: root.activeVehicle
                           ? qsTr("Sys %1 · Comp %2")
                                 .arg(root.activeVehicle.id)
                                 .arg(root._hasTelemetry ? root.telemetry.defaultComponentId : qsTr("--"))
                           : qsTr("Disconnected")
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("MAVLink capabilities")
                value: root._hasCaps ? root.capabilities.mavlinkCapabilitiesSummary : qsTr("Unknown")
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("Link & HEARTBEAT")
                valueObjectName: "vegaSummary_heartbeatValue"
                value: {
                    if (!root._hasTelemetry || !root.telemetry.linkActive) {
                        return qsTr("Disconnected")
                    }
                    if (root.telemetry.telemetryStale) {
                        return qsTr("Telemetry stale")
                    }
                    const age = root.telemetry.lastHeartbeatAgeMs
                    const ageText = age >= 0 ? qsTr("%1 ms").arg(age) : qsTr("--")
                    return root.telemetry.heartbeatFresh
                               ? qsTr("Connected · HB fresh (%1)").arg(ageText)
                               : qsTr("Connected · HB stale (%1)").arg(ageText)
                }
                valueColor: !root._hasTelemetry || !root.telemetry.linkActive
                                ? VEGATheme.statusNeutral
                                : (root._hbLive ? VEGATheme.statusHealthy : VEGATheme.statusWarning)
                detail: root._hasCaps && root.capabilities.connectionDetail !== ""
                            ? root.capabilities.connectionDetail
                            : qsTr("Other MAVLink messages do not keep HEARTBEAT status alive")
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("Configured frame (RAM)")
                value: {
                    if (!root._hasCaps || root.capabilities.frameParamState !== VEGACapabilityModel.Available) {
                        return qsTr("Unknown")
                    }
                    if (root.capabilities.frameTypeValue === 0) {
                        return qsTr("Quad Plus (0)")
                    }
                    if (root.capabilities.frameTypeValue === 1) {
                        return qsTr("Quad X (1)")
                    }
                    return qsTr("%1 / %2").arg(root.capabilities.frameClassLabel).arg(root.capabilities.frameTypeLabel)
                }
                labelColumnWidth: root._summaryLabelWidth
                showDivider: false
            }
        }

        VEGACard {
            objectName: "vegaSummary_telemetryCard"
            Layout.fillWidth: true
            Layout.fillHeight: root._twoColSummary
            Layout.alignment: Qt.AlignTop
            title: qsTr("Live System Health & Telemetry")
            subtitle: qsTr("Measured MAVLink feeds (unavailable, stale, or non-finite fields are never fabricated)")

            VEGAKeyValueRow {
                label: qsTr("System health")
                valueObjectName: "vegaSummary_systemHealthValue"
                value: root._systemHealthSummaryValue
                valueColor: root._systemHealthSummaryColor
                detail: root._hasCaps ? root.capabilities.sysHealthDetail : qsTr("Awaiting HEARTBEAT")
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("Attitude (roll / pitch / yaw)")
                detail: qsTr("ATTITUDE #30 / VehicleFactGroup")
                valueObjectName: "vegaSummary_attitudeValue"
                value: (root._linkLive && root.telemetry.attitudeValid &&
                        isFinite(root.telemetry.rollDeg) && isFinite(root.telemetry.pitchDeg) &&
                        isFinite(root.telemetry.yawDeg))
                           ? qsTr("%1° / %2° / %3°")
                                 .arg(root.telemetry.rollDeg.toFixed(1))
                                 .arg(root.telemetry.pitchDeg.toFixed(1))
                                 .arg(root.telemetry.yawDeg.toFixed(1))
                           : qsTr("Unavailable")
                valueColor: (root._linkLive && root.telemetry.attitudeValid)
                                ? VEGATheme.textPrimary
                                : VEGATheme.statusNeutral
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("Barometric altitude")
                detail: qsTr("HIGHRES_IMU #105 / GLOBAL_POSITION_INT #33 (DPS368)")
                valueObjectName: "vegaSummary_baroAltValue"
                value: {
                    if (!root._linkLive || !root.telemetry.baroTelemetryValid ||
                            !isFinite(root.telemetry.absPressureHpa)) {
                        return qsTr("Unavailable")
                    }
                    if (root.telemetry.relativeAltValid && isFinite(root.telemetry.relativeAltM)) {
                        return qsTr("%1 m AGL · %2 hPa")
                                   .arg(root.telemetry.relativeAltM.toFixed(2))
                                   .arg(root.telemetry.absPressureHpa.toFixed(1))
                    }
                    if (root.telemetry.pressureAltitudeValid && isFinite(root.telemetry.pressureAltM)) {
                        return qsTr("%1 m · %2 hPa")
                                   .arg(root.telemetry.pressureAltM.toFixed(2))
                                   .arg(root.telemetry.absPressureHpa.toFixed(1))
                    }
                    return qsTr("%1 hPa (AGL unavailable)").arg(root.telemetry.absPressureHpa.toFixed(1))
                }
                valueColor: (root._linkLive && root.telemetry.baroTelemetryValid)
                                ? VEGATheme.textPrimary
                                : VEGATheme.statusNeutral
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("CPU load / loop rate")
                detail: qsTr("SYS_STATUS #1 / CPU_PCT (%) / LOOP_HZ (Hz)")
                valueObjectName: "vegaSummary_cpuLoadValue"
                value: {
                    if (!root._linkLive) {
                        return qsTr("Unavailable")
                    }
                    const hasCpu = (root.telemetry.cpuPctValid && isFinite(root.telemetry.cpuPct)) ||
                                   (root.telemetry.sysStatusValid && isFinite(root.telemetry.cpuLoadPct))
                    const hasLoop = root.telemetry.loopHzValid && isFinite(root.telemetry.loopHz)
                    if (!hasCpu && !hasLoop) {
                        return qsTr("Unavailable")
                    }
                    const cpuText = (root.telemetry.cpuPctValid && isFinite(root.telemetry.cpuPct))
                                        ? qsTr("%1%").arg(root.telemetry.cpuPct.toFixed(1))
                                        : ((root.telemetry.sysStatusValid && isFinite(root.telemetry.cpuLoadPct))
                                               ? qsTr("%1%").arg(root.telemetry.cpuLoadPct.toFixed(1))
                                               : qsTr("--"))
                    return hasLoop
                               ? qsTr("%1 · %2 Hz").arg(cpuText).arg(root.telemetry.loopHz.toFixed(0))
                               : cpuText
                }
                valueColor: (root._linkLive && (root.telemetry.cpuPctValid || root.telemetry.sysStatusValid ||
                                                root.telemetry.loopHzValid))
                                ? VEGATheme.textPrimary
                                : VEGATheme.statusNeutral
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("RAM usage")
                detail: qsTr("NAMED_VALUE_FLOAT RAM_PCT (low-priority rotation, 15 s timeout)")
                valueObjectName: "vegaSummary_ramValue"
                value: (root._linkLive && root.telemetry.ramPctValid && isFinite(root.telemetry.ramPct))
                           ? qsTr("%1%").arg(root.telemetry.ramPct.toFixed(1))
                           : qsTr("Unavailable")
                valueColor: (root._linkLive && root.telemetry.ramPctValid && isFinite(root.telemetry.ramPct))
                                ? (root.telemetry.ramPct >= 90 ? VEGATheme.statusWarning : VEGATheme.textPrimary)
                                : VEGATheme.statusNeutral
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("Max task duration")
                detail: qsTr("NAMED_VALUE_FLOAT TASK_MAX (worst task execution, 15 s timeout)")
                valueObjectName: "vegaSummary_taskMaxValue"
                value: (root._linkLive && root.telemetry.taskMaxValid && isFinite(root.telemetry.taskMaxUs))
                           ? qsTr("%1 µs").arg(root.telemetry.taskMaxUs.toFixed(0))
                           : qsTr("Unavailable")
                valueColor: (root._linkLive && root.telemetry.taskMaxValid && isFinite(root.telemetry.taskMaxUs))
                                ? VEGATheme.textPrimary
                                : VEGATheme.statusNeutral
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("Battery voltage")
                detail: qsTr("SYS_STATUS ADC · current / SoC unsupported")
                valueObjectName: "vegaSummary_batteryValue"
                value: (root._linkLive && root.telemetry.batteryVoltageValid &&
                        isFinite(root.telemetry.batteryVoltageV))
                           ? qsTr("%1 V").arg(root.telemetry.batteryVoltageV.toFixed(2))
                           : qsTr("Unavailable")
                valueColor: (root._linkLive && root.telemetry.batteryVoltageValid &&
                             isFinite(root.telemetry.batteryVoltageV))
                                ? VEGATheme.textPrimary
                                : VEGATheme.statusNeutral
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            VEGAKeyValueRow {
                objectName: "vegaSummary_modeRow"
                label: qsTr("Reported mode / arm state")
                detail: qsTr("HEARTBEAT #0 only")
                value: {
                    if (!root._hbLive) {
                        return root._hasTelemetry && root.telemetry.linkActive && !root.telemetry.telemetryStale
                                   ? qsTr("Unavailable (HEARTBEAT stale)")
                                   : qsTr("Unavailable")
                    }
                    const mode = root.telemetry.flightModeLabel !== "" ? root.telemetry.flightModeLabel : qsTr("Unknown")
                    const state = root.telemetry.armed ? qsTr("Armed") : qsTr("Disarmed")
                    return qsTr("%1 · %2").arg(mode).arg(state)
                }
                valueColor: root._hbLive
                                ? (root.telemetry.armed ? VEGATheme.statusWarning : VEGATheme.textPrimary)
                                : VEGATheme.statusNeutral
                labelColumnWidth: root._summaryLabelWidth
                showDivider: false
            }
        }

        VEGACard {
            objectName: "vegaSummary_storageCard"
            Layout.fillWidth: true
            Layout.fillHeight: root._twoColSummary
            Layout.alignment: Qt.AlignTop
            title: qsTr("Storage Health")
            subtitle: qsTr("MicroSD logging (SD_STATUS) kept strictly separate from U5 A/B NOR parameter flash")

            VEGAKeyValueRow {
                label: qsTr("MicroSD logging status")
                valueObjectName: "vegaSummary_sdStatusValue"
                value: (root._linkLive && root.telemetry.sdStatusValid)
                           ? root.telemetry.sdStatusLabel
                           : qsTr("Unavailable")
                valueColor: (root._linkLive && root.telemetry.sdStatusValid)
                                ? (root.telemetry.sdStatus === 3
                                       ? VEGATheme.statusFault
                                       : (root.telemetry.sdStatus === 1 || root.telemetry.sdStatus === 2
                                              ? VEGATheme.statusHealthy
                                              : VEGATheme.statusWarning))
                                : VEGATheme.statusNeutral
                detail: qsTr("NAMED_VALUE_INT SD_STATUS (0=idle/not mounted, 1=ready, 2=recording, 3=fault)")
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("Live STOR_SEQ telemetry")
                valueObjectName: "vegaSummary_storSeqValue"
                value: (root._linkLive && root.telemetry.storSeqValid)
                           ? qsTr("seq %1").arg(root.telemetry.storSeq)
                           : qsTr("Unavailable")
                valueColor: (root._linkLive && root.telemetry.storSeqValid)
                                ? VEGATheme.textPrimary
                                : VEGATheme.statusNeutral
                detail: qsTr("NAMED_VALUE_INT STOR_SEQ from firmware parameter store")
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("SPI / SD error counter")
                valueObjectName: "vegaSummary_spiSdErrValue"
                value: (root._linkLive && root.telemetry.sysStatusValid)
                           ? String(root.telemetry.sysErrorsCount2)
                           : qsTr("Unavailable")
                valueColor: (root._linkLive && root.telemetry.sysStatusValid)
                                ? (root.telemetry.sysErrorsCount2 > 0 ? VEGATheme.statusWarning : VEGATheme.textPrimary)
                                : VEGATheme.statusNeutral
                detail: qsTr("SYS_STATUS.errors_count2 (SPI / MicroSD cumulative error count)")
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("Parameter storage (U5 flash)")
                valueObjectName: "vegaSummary_paramStorageValue"
                value: {
                    if (!root._controller) {
                        return qsTr("Unavailable")
                    }
                    const base = qsTr("%1/%2 (%3)")
                                     .arg(root._controller.loadedCount)
                                     .arg(root._controller.expectedCount)
                                     .arg(root._controller.readStateLabel)
                    if (!root._controller.calVolatile) {
                        if (root._controller.flashDirtyCount > 0) {
                            return qsTr("%1 · seq %2 · %3 unsaved to flash")
                                       .arg(base)
                                       .arg(root._controller.storSeq)
                                       .arg(root._controller.flashDirtyCount)
                        }
                        return qsTr("%1 · flash seq %2").arg(base).arg(root._controller.storSeq)
                    }
                    if (root._controller.dirtyCount > 0) {
                        return qsTr("%1 · %2 unsaved").arg(base).arg(root._controller.dirtyCount)
                    }
                    return base
                }
                valueColor: (root._controller && (root._controller.dirtyCount > 0 || root._controller.flashDirtyCount > 0 ||
                                                 root._controller.hasRebootRequired || root._controller.storageFallbackActive))
                                ? VEGATheme.warningText
                                : VEGATheme.textPrimary
                detail: {
                    if (!root._controller) {
                        return ""
                    }
                    if (!root._controller.calVolatile) {
                        if (root._controller.hasRebootRequired ||
                            (root._hbLive && root.telemetry.prearmRebootRequired)) {
                            return qsTr("U5 A/B flash active · Reboot required to apply frame/orientation changes")
                        }
                        if (root._controller.storageFallbackActive) {
                            return qsTr("U5 flash blank/fallback (PREARM 0x0800) · save defaults to clear")
                        }
                        return root._controller.flashDirtyCount > 0
                                   ? qsTr("U5 A/B flash active · %1 RAM change(s) pending Save to Flash")
                                         .arg(root._controller.flashDirtyCount)
                                   : qsTr("U5 A/B flash synced (CAL_VOLATILE = 0)")
                    }
                    return root._controller.dirtyCount > 0
                               ? qsTr("Volatile RAM table · %1 unapplied local draft(s)")
                                     .arg(root._controller.dirtyCount)
                               : qsTr("Volatile RAM table · changes reset on power cycle")
                }
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            Flow {
                Layout.fillWidth: true
                spacing: VEGATheme.controlGap

                QGCButton {
                    objectName: "vegaSummary_openParamsBtn"
                    text: qsTr("Open Parameters")
                    onClicked: root.navigateToSection("parameters")
                }

                QGCButton {
                    objectName: "vegaSummary_openIntelBtn"
                    text: qsTr("Open Flight Intelligence")
                    onClicked: root.navigateToSection("intelligence")
                }
            }
        }

        VEGACard {
            objectName: "vegaSummary_commsCard"
            Layout.fillWidth: true
            Layout.fillHeight: root._twoColSummary
            Layout.alignment: Qt.AlignTop
            title: qsTr("Communication Diagnostics")
            subtitle: qsTr("Unavailable counters are never shown as zero errors")

            VEGAKeyValueRow {
                label: qsTr("Host RX rate / packet loss")
                valueObjectName: "vegaSummary_linkStatsValue"
                value: {
                    if (!root._hasTelemetry || !root.telemetry.linkActive) {
                        return qsTr("Unavailable")
                    }
                    const hbAgeText = (root.telemetry.lastHeartbeatAgeMs >= 0)
                                          ? qsTr("%1 ms").arg(root.telemetry.lastHeartbeatAgeMs)
                                          : qsTr("--")
                    return qsTr("%1 Hz · %2% loss · HB %3")
                               .arg(root.telemetry.rxRateHz.toFixed(1))
                               .arg(root.telemetry.hostLossPercent.toFixed(1))
                               .arg(hbAgeText)
                }
                valueColor: (root._hasTelemetry && root.telemetry.linkActive)
                                ? (root.telemetry.hostLossPercent >= 5.0 ? VEGATheme.warningText : VEGATheme.textPrimary)
                                : VEGATheme.statusNeutral
                detail: (root._hasTelemetry && root.telemetry.linkActive)
                            ? qsTr("Host RX %1 pkts (%2 lost) · HB jitter %3 ms")
                                  .arg(root.telemetry.hostRxCount)
                                  .arg(root.telemetry.hostLossCount)
                                  .arg(root.telemetry.heartbeatJitterMs.toFixed(1))
                            : qsTr("Not connected — awaiting active MAVLink link")
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("UART RX errors (RX_ERR)")
                valueObjectName: "vegaSummary_rxErrValue"
                value: (root._linkLive && root.telemetry.rxErrors >= 0)
                           ? String(root.telemetry.rxErrors)
                           : qsTr("Unavailable")
                valueColor: (root._linkLive && root.telemetry.rxErrors >= 0)
                                ? (root.telemetry.rxErrors > 0 ? VEGATheme.statusWarning : VEGATheme.textPrimary)
                                : VEGATheme.statusNeutral
                detail: qsTr("UART line errors + hardware overruns (15 s timeout)")
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("UART RX overflow (RX_OVF)")
                valueObjectName: "vegaSummary_rxOvfValue"
                value: (root._linkLive && root.telemetry.rxOverflow >= 0)
                           ? String(root.telemetry.rxOverflow)
                           : qsTr("Unavailable")
                valueColor: (root._linkLive && root.telemetry.rxOverflow >= 0)
                                ? (root.telemetry.rxOverflow > 0 ? VEGATheme.statusWarning : VEGATheme.textPrimary)
                                : VEGATheme.statusNeutral
                detail: qsTr("UART RX ring-buffer overflow count (15 s timeout)")
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("FW TX drops (errors_comm)")
                valueObjectName: "vegaSummary_txDropsValue"
                value: (root._linkLive && root.telemetry.sysStatusValid)
                           ? qsTr("%1 (%2% drop)").arg(root.telemetry.commErrors).arg(root.telemetry.commDropRatePct.toFixed(2))
                           : qsTr("Unavailable")
                valueColor: (root._linkLive && root.telemetry.sysStatusValid)
                                ? (root.telemetry.commErrors > 0 ? VEGATheme.statusWarning : VEGATheme.textPrimary)
                                : VEGATheme.statusNeutral
                detail: qsTr("SYS_STATUS.errors_comm = firmware TX drops (not RX errors)")
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("I2C / Overruns / Watchdog")
                valueObjectName: "vegaSummary_sysErrCountersValue"
                value: (root._linkLive && root.telemetry.sysStatusValid)
                           ? qsTr("I2C %1 · OVR %2 · WDT %3")
                                 .arg(root.telemetry.sysErrorsCount1)
                                 .arg(root.telemetry.sysErrorsCount3)
                                 .arg(root.telemetry.sysErrorsCount4)
                           : qsTr("Unavailable")
                valueColor: (root._linkLive && root.telemetry.sysStatusValid)
                                ? ((root.telemetry.sysErrorsCount1 > 0 || root.telemetry.sysErrorsCount3 > 0 ||
                                    root.telemetry.sysErrorsCount4 > 0) ? VEGATheme.statusWarning : VEGATheme.textPrimary)
                                : VEGATheme.statusNeutral
                detail: qsTr("SYS_STATUS errors_count1 (I2C recoveries), count3 (loop overruns), count4 (watchdog resets)")
                labelColumnWidth: root._summaryLabelWidth
                showDivider: false
            }
        }

        VEGACard {
            objectName: "vegaSummary_prearmCard"
            Layout.fillWidth: true
            Layout.columnSpan: root._twoColSummary ? 2 : 1
            title: qsTr("Pre-Arm Blockers (PREARM_MSK)")
            subtitle: {
                if (!root._hasTelemetry || !root.telemetry.linkActive || root.telemetry.telemetryStale) {
                    return qsTr("Awaiting live PREARM_MSK (#252) and SYS_STATUS telemetry")
                }
                if (root.telemetry.prearmMaskValid) {
                    return root.telemetry.prearmMask === 0
                               ? qsTr("PREARM_MSK 0x0000 · All firmware pre-arm check bits clear")
                               : qsTr("PREARM_MSK %1 · %2 active firmware pre-arm blocker(s)")
                                     .arg(root._prearmMaskHex)
                                     .arg(root._prearmBlockers.length)
                }
                return root._prearmBlocked
                           ? qsTr("SYS_STATUS reports pre-arm checks failing (awaiting PREARM_MSK bitmask)")
                           : qsTr("Awaiting PREARM_MSK (#252 NAMED_VALUE_INT)")
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: VEGATheme.controlGap

                QGCLabel {
                    Layout.fillWidth: true
                    text: {
                        if (!root._hbLive) {
                            return root._hasTelemetry && root.telemetry.linkActive && !root.telemetry.telemetryStale
                                       ? qsTr("Pre-arm bitmask unavailable (HEARTBEAT stale)")
                                       : qsTr("Pre-arm bitmask unavailable")
                        }
                        if (root.telemetry.prearmMaskValid) {
                            if (root.telemetry.prearmMask === 0) {
                                return qsTr("Clear (0x0000) — no blockers reported")
                            }
                            return qsTr("%1 active blocker(s) decoded (%2)")
                                       .arg(root._prearmBlockers.length)
                                       .arg(root._prearmMaskHex)
                        }
                        return root._prearmBlocked
                                   ? qsTr("Pre-arm blocked in SYS_STATUS")
                                   : qsTr("Bitmask not yet received")
                    }
                    color: !root._hbLive || !root.telemetry.prearmMaskValid
                               ? VEGATheme.statusNeutral
                               : (root._prearmBlocked ? VEGATheme.warningText : VEGATheme.statusHealthy)
                    font.bold: true
                    wrapMode: Text.WordWrap
                }

                QGCButton {
                    objectName: "vegaSummary_prearmToggle"
                    text: root._prearmExpanded
                              ? qsTr("Hide Blockers")
                              : qsTr("Inspect Blockers (%1)").arg(root._prearmBlockers.length)
                    enabled: root._prearmBlockers.length > 0
                    onClicked: root._prearmExpanded = !root._prearmExpanded
                }
            }

            ColumnLayout {
                objectName: "vegaSummary_prearmDrawer"
                Layout.fillWidth: true
                visible: root._prearmExpanded && root._prearmBlockers.length > 0
                spacing: VEGATheme.rowSpacing

                Repeater {
                    model: root._prearmBlockers

                    Rectangle {
                        id: blockerRow
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: blockerInner.implicitHeight + VEGATheme.cardPadding * 0.65
                        color: VEGATheme.bgInset
                        border.width: 1
                        border.color: VEGATheme.borderDivider
                        radius: ScreenTools.defaultBorderRadius

                        RowLayout {
                            id: blockerInner
                            anchors.fill: parent
                            anchors.margins: VEGATheme.cardPadding * 0.45
                            spacing: VEGATheme.controlGap

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: VEGATheme.controlGap

                                    QGCLabel {
                                        Layout.fillWidth: true
                                        text: qsTr("%1 (bit %2 · %3)")
                                                  .arg(blockerRow.modelData.label)
                                                  .arg(blockerRow.modelData.bit)
                                                  .arg(blockerRow.modelData.key)
                                        color: blockerRow.modelData.severity === "Critical"
                                                   ? VEGATheme.statusFault
                                                   : (blockerRow.modelData.severity === "Info"
                                                          ? VEGATheme.statusInfo
                                                          : VEGATheme.statusWarning)
                                        font.bold: true
                                        wrapMode: Text.WordWrap
                                    }

                                    VEGAStatusText {
                                        labelOverride: blockerRow.modelData.severity
                                                           ? qsTr("%1 · %2").arg(blockerRow.modelData.severity).arg(blockerRow.modelData.fixCategory)
                                                           : qsTr("Warning")
                                        colorOverride: blockerRow.modelData.severity === "Critical"
                                                           ? VEGATheme.statusFault
                                                           : (blockerRow.modelData.severity === "Info"
                                                                  ? VEGATheme.statusInfo
                                                                  : VEGATheme.statusWarning)
                                    }
                                }

                                QGCLabel {
                                    Layout.fillWidth: true
                                    text: blockerRow.modelData.subsystem
                                              ? qsTr("%1 — %2").arg(blockerRow.modelData.subsystem).arg(blockerRow.modelData.why)
                                              : blockerRow.modelData.detail
                                    color: VEGATheme.textSecondary
                                    font.pointSize: ScreenTools.smallFontPointSize
                                    wrapMode: Text.WordWrap
                                }

                                QGCLabel {
                                    Layout.fillWidth: true
                                    visible: blockerRow.modelData.action !== undefined && blockerRow.modelData.action !== ""
                                    text: qsTr("Action: %1").arg(blockerRow.modelData.action)
                                    color: VEGATheme.muted
                                    font.pointSize: ScreenTools.smallFontPointSize
                                    wrapMode: Text.WordWrap
                                }
                            }

                            QGCButton {
                                objectName: "vegaSummary_prearmJump_" + blockerRow.modelData.key
                                text: qsTr("Open Page")
                                enabled: Boolean(blockerRow.modelData.sectionId && blockerRow.modelData.sectionId !== "")
                                onClicked: {
                                    if (blockerRow.modelData.sectionId && blockerRow.modelData.sectionId !== "") {
                                        root.navigateToSection(blockerRow.modelData.sectionId)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        VEGACard {
            objectName: "vegaSummary_hardwareCard"
            Layout.fillWidth: true
            Layout.columnSpan: root._twoColSummary ? 2 : 1
            title: qsTr("Hardware and Subsystems")
            subtitle: qsTr("Verified hardware sensors and protocol subsystem availability")

            GridLayout {
                Layout.fillWidth: true
                columns: root._twoColHardware ? 2 : 1
                columnSpacing: VEGATheme.gridGap
                rowSpacing: VEGATheme.cardBodySpacing * 1.4

                Repeater {
                    model: root._subsystemRows

                    Rectangle {
                        id: subCell
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        implicitHeight: subCol.implicitHeight + VEGATheme.cardPadding * 1.15
                        color: VEGATheme.bgInset
                        border.width: 1
                        border.color: VEGATheme.borderDivider
                        radius: ScreenTools.defaultBorderRadius

                        ColumnLayout {
                            id: subCol
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: VEGATheme.cardPadding * 0.65
                            spacing: VEGATheme.rowSpacing * 1.5

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: VEGATheme.controlGap

                                QGCLabel {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    text: subCell.modelData.label
                                    color: VEGATheme.textPrimary
                                    font.pointSize: ScreenTools.defaultFontPointSize
                                    font.bold: true
                                    wrapMode: Text.WordWrap
                                }

                                QGCLabel {
                                    visible: subCell.modelData.value !== ""
                                    text: subCell.modelData.value
                                    color: VEGATheme.textPrimary
                                    font.pointSize: ScreenTools.smallFontPointSize
                                    font.bold: true
                                    horizontalAlignment: Text.AlignRight
                                }

                                VEGAStatusText {
                                    Layout.alignment: Qt.AlignVCenter
                                    capabilityState: subCell.modelData.state
                                }
                            }

                            QGCLabel {
                                Layout.fillWidth: true
                                text: subCell.modelData.detail
                                color: VEGATheme.textSecondary
                                font.pointSize: ScreenTools.smallFontPointSize
                                wrapMode: Text.WordWrap
                            }
                        }
                    }
                }
            }
        }

        VEGACard {
            Layout.fillWidth: true
            Layout.columnSpan: root._twoColSummary ? 2 : 1
            title: qsTr("Quick Actions & Flash Persistence")
            subtitle: (root._controller && !root._controller.calVolatile)
                          ? qsTr("Switch flight mode, arm/disarm safely, or commit RAM parameters to U5 A/B NOR flash.")
                          : qsTr("Flash storage inactive (CAL_VOLATILE = 1) · Configuration and missions use RAM only.")

            RowLayout {
                Layout.fillWidth: true
                spacing: VEGATheme.controlGap

                QGCButton {
                    objectName: "vegaSummary_armButton"
                    text: (root._hbLive && root.telemetry.armed) ? qsTr("Disarm Vehicle") : qsTr("Arm Vehicle")
                    primary: (root._hbLive && root.telemetry.armed) || root._canNormalArm
                    enabled: root._hbLive && (root.telemetry.armed || root._canNormalArm)
                    onClicked: {
                        if (root.activeVehicle && root._hbLive) {
                            const nextArm = !root.telemetry.armed
                            root.activeVehicle.sendCommand(root.telemetry.defaultComponentId, 400, true,
                                                           nextArm ? 1.0 : 0.0, 0.0)
                        }
                    }
                }

                QGCLabel {
                    text: qsTr("Flight mode:")
                    color: VEGATheme.textSecondary
                }

                QGCComboBox {
                    id: summaryModeCombo
                    objectName: "vegaSummary_modeCombo"
                    Layout.preferredWidth: ScreenTools.defaultFontPixelWidth * 18
                    enabled: root.activeVehicle !== null && root._hbLive &&
                             root.activeVehicle.flightModeSetAvailable
                    model: root.activeVehicle ? root.activeVehicle.flightModes : []
                    currentIndex: (root.activeVehicle && root.activeVehicle.flightModes)
                                      ? root.activeVehicle.flightModes.indexOf(root.activeVehicle.flightMode)
                                      : -1
                    onActivated: function(index) {
                        if (root.activeVehicle && root._hbLive && index >= 0) {
                            root.activeVehicle.setFlightMode(root.activeVehicle.flightModes[index])
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                QGCButton {
                    objectName: "vegaSummary_saveFlashButton"
                    primary: root._controller !== null && root._controller.canSaveToFlash
                    text: (root._controller && root._controller.storageOperationInProgress)
                              ? qsTr("Saving to Flash...")
                              : qsTr("Save Parameters to Flash")
                    enabled: root._controller !== null && root._controller.canSaveToFlash
                    onClicked: {
                        if (root._controller) {
                            root._controller.saveParametersToFlash()
                        }
                    }
                }
            }

            QGCLabel {
                Layout.fillWidth: true
                text: {
                    if (root._controller && !root._controller.calVolatile) {
                        if (root._controller.hasRebootRequired ||
                            (root._hasTelemetry && root.telemetry.prearmRebootRequired)) {
                            return qsTr("Frame or board orientation changed in RAM — Save to Flash and power-cycle/reboot board to apply on startup. Missions still clear on reboot.")
                        }
                        if (root._controller.flashDirtyCount > 0) {
                            return qsTr("%1 confirmed RAM change(s) pending flash commit (current STOR_SEQ = %2).")
                                       .arg(root._controller.flashDirtyCount)
                                       .arg(root._controller.storSeq)
                        }
                        if (root._controller.storageFallbackActive) {
                            return qsTr("U5 A/B flash has no valid commit yet (PREARM_MSK 0x0800). Click Save Parameters to Flash to write initial sector.")
                        }
                        return qsTr("Flash and RAM are in sync (STOR_SEQ = %1). Missions remain volatile in RAM.")
                                   .arg(root._controller.storSeq)
                    }
                    return qsTr("Arming and ESC outputs are locked off in this bench build. Parameter changes and missions are lost when you reset the board.")
                }
                color: (root._controller && (root._controller.hasRebootRequired ||
                                             root._controller.flashDirtyCount > 0 ||
                                             (root._hasTelemetry && root.telemetry.prearmRebootRequired)))
                           ? VEGATheme.warningText
                           : VEGATheme.textSecondary
                font.pointSize: ScreenTools.smallFontPointSize
                wrapMode: Text.WordWrap
            }
        }
    }
}
