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
    readonly property var _controller: root.parameterController
                                         ? root.parameterController
                                         : (root.activeVehicle && root.activeVehicle.autopilotPlugin
                                                ? root.activeVehicle.autopilotPlugin.parameterController
                                                : null)
    readonly property bool _prearmBlocked: (root._hasCaps && root.capabilities.prearmCheckBlocked) ||
                                           (root._hasTelemetry && root.telemetry.prearmMaskValid &&
                                            root.telemetry.prearmMask !== 0)
    readonly property var _unlockEntry: root._controller ? root._controller.entryForName("FLIGHT_UNLOCK") : null
    readonly property var _motorEnableEntry: root._controller ? root._controller.entryForName("MOTOR_ENABLE") : null
    readonly property bool _canNormalArm: root._hasTelemetry && root.telemetry.linkActive && !root.telemetry.telemetryStale &&
                                          !root.telemetry.armed && root.telemetry.prearmMaskValid &&
                                          root.telemetry.prearmMask === 0 &&
                                          root._unlockEntry !== null && root._unlockEntry.confirmedValue !== 0 &&
                                          root._motorEnableEntry !== null && root._motorEnableEntry.confirmedValue !== 0
    readonly property var _prearmBlockers: (root._hasTelemetry && root.telemetry.prearmMaskValid)
                                               ? root.telemetry.prearmBlockers
                                               : []
    readonly property string _prearmMaskHex: (root._hasTelemetry && root.telemetry.prearmMaskValid)
                                                 ? "0x" + root.telemetry.prearmMask.toString(16).toUpperCase().padStart(4, "0")
                                                 : ""
    readonly property string _systemHealthSummaryValue: {
        if (!root._hasTelemetry || !root.telemetry.linkActive) {
            return qsTr("Disconnected")
        }
        if (root.telemetry.telemetryStale) {
            return qsTr("Telemetry Stale")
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
            return root.telemetry.sysHealthLabel
        }
        return root._hasCaps ? root.capabilities.sysHealthLabel : qsTr("Awaiting HEARTBEAT")
    }
    readonly property color _systemHealthSummaryColor: {
        if (!root._hasTelemetry || !root.telemetry.linkActive) {
            return VEGATheme.muted
        }
        if (root.telemetry.telemetryStale || (root.telemetry.sysHealthValid && root.telemetry.sysHealthCode >= 2)) {
            return VEGATheme.statusFault
        }
        if (root._prearmBlocked || (root.telemetry.sysHealthValid && root.telemetry.sysHealthCode === 1)) {
            return VEGATheme.statusWarning
        }
        return VEGATheme.statusHealthy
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
            title: qsTr("Vehicle")
            subtitle: qsTr("Confirmed firmware identity and volatile parameter state")

            VEGAKeyValueRow {
                label: qsTr("Platform")
                value: qsTr("VEGA ARIES")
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
                label: qsTr("MAVLink capabilities")
                value: root._hasCaps ? root.capabilities.mavlinkCapabilitiesSummary : qsTr("Unknown")
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("Connection")
                value: root._hasCaps && root.capabilities.connectionDetail !== ""
                           ? root.capabilities.connectionDetail
                           : qsTr("Unavailable")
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
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("Parameter storage")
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
                                                 root._controller.hasRebootRequired))
                                ? VEGATheme.warningText
                                : VEGATheme.textPrimary
                detail: {
                    if (!root._controller) {
                        return ""
                    }
                    if (!root._controller.calVolatile) {
                        if (root._controller.hasRebootRequired ||
                            (root._hasTelemetry && root.telemetry.prearmRebootRequired)) {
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
                showDivider: false
            }
        }

        VEGACard {
            objectName: "vegaSummary_telemetryCard"
            Layout.fillWidth: true
            Layout.fillHeight: root._twoColSummary
            Layout.alignment: Qt.AlignTop
            title: qsTr("Live Telemetry")
            subtitle: qsTr("Measured MAVLink feeds (unavailable fields are never fabricated)")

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
                detail: qsTr("ATTITUDE / VehicleFactGroup")
                valueObjectName: "vegaSummary_attitudeValue"
                value: (root._hasTelemetry && root.telemetry.attitudeValid)
                           ? qsTr("%1° / %2° / %3°")
                                 .arg(root.telemetry.rollDeg.toFixed(1))
                                 .arg(root.telemetry.pitchDeg.toFixed(1))
                                 .arg(root.telemetry.yawDeg.toFixed(1))
                           : qsTr("Unavailable")
                valueColor: (root._hasTelemetry && root.telemetry.attitudeValid)
                                ? VEGATheme.textPrimary
                                : VEGATheme.muted
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("Barometric altitude")
                detail: qsTr("HIGHRES_IMU / GLOBAL_POSITION_INT")
                valueObjectName: "vegaSummary_baroAltValue"
                value: {
                    if (!root._hasTelemetry || !root.telemetry.baroTelemetryValid) {
                        return qsTr("Unavailable")
                    }
                    if (root.telemetry.relativeAltValid) {
                        return qsTr("%1 m AGL · %2 hPa")
                                   .arg(root.telemetry.relativeAltM.toFixed(2))
                                   .arg(root.telemetry.absPressureHpa.toFixed(1))
                    }
                    return qsTr("%1 m · %2 hPa")
                               .arg(root.telemetry.pressureAltM.toFixed(2))
                               .arg(root.telemetry.absPressureHpa.toFixed(1))
                }
                valueColor: (root._hasTelemetry && root.telemetry.baroTelemetryValid)
                                ? VEGATheme.textPrimary
                                : VEGATheme.muted
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("CPU load / loop rate")
                detail: qsTr("SYS_STATUS / CPU_PCT / LOOP_HZ")
                valueObjectName: "vegaSummary_cpuLoadValue"
                value: {
                    if (!root._hasTelemetry) {
                        return qsTr("Unavailable")
                    }
                    const hasCpu = root.telemetry.cpuPctValid || root.telemetry.sysStatusValid
                    const hasLoop = root.telemetry.loopHzValid
                    if (!hasCpu && !hasLoop) {
                        return qsTr("Unavailable")
                    }
                    const cpuText = root.telemetry.cpuPctValid
                                        ? qsTr("%1%").arg(root.telemetry.cpuPct.toFixed(1))
                                        : (root.telemetry.sysStatusValid
                                               ? qsTr("%1%").arg(root.telemetry.cpuLoadPct.toFixed(1))
                                               : qsTr("--"))
                    return hasLoop
                               ? qsTr("%1 · %2 Hz").arg(cpuText).arg(root.telemetry.loopHz.toFixed(0))
                               : cpuText
                }
                valueColor: (root._hasTelemetry && (root.telemetry.cpuPctValid || root.telemetry.sysStatusValid || root.telemetry.loopHzValid))
                                ? VEGATheme.textPrimary
                                : VEGATheme.muted
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("Battery voltage")
                detail: qsTr("SYS_STATUS ADC · current / SoC unsupported")
                valueObjectName: "vegaSummary_batteryValue"
                value: {
                    if (root._hasTelemetry && root.telemetry.batteryVoltageValid) {
                        return qsTr("%1 V").arg(root.telemetry.batteryVoltageV.toFixed(2))
                    }
                    if (root._hasCaps && root.capabilities.batteryVoltageKnown) {
                        return qsTr("%1 V").arg(root.capabilities.batteryVoltageV.toFixed(2))
                    }
                    return qsTr("Unavailable")
                }
                valueColor: ((root._hasTelemetry && root.telemetry.batteryVoltageValid) ||
                             (root._hasCaps && root.capabilities.batteryVoltageKnown))
                                ? VEGATheme.textPrimary
                                : VEGATheme.muted
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            VEGAKeyValueRow {
                objectName: "vegaSummary_modeRow"
                label: qsTr("Reported mode / arm state")
                value: {
                    if (!root._hasTelemetry || !root.telemetry.linkActive || root.telemetry.telemetryStale) {
                        return qsTr("Unavailable")
                    }
                    const state = root.telemetry.armed ? qsTr("Armed") : qsTr("Disarmed")
                    return qsTr("%1 · %2").arg(root.telemetry.flightModeLabel).arg(state)
                }
                labelColumnWidth: root._summaryLabelWidth
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("MAVLink RX / packet loss")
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
                                : VEGATheme.muted
                detail: (root._hasTelemetry && root.telemetry.linkActive)
                            ? qsTr("Host RX %1 pkts (%2 lost) · FW err %3 · HB jitter %4 ms")
                                  .arg(root.telemetry.hostRxCount)
                                  .arg(root.telemetry.hostLossCount)
                                  .arg(root.telemetry.commErrors)
                                  .arg(root.telemetry.heartbeatJitterMs.toFixed(1))
                            : qsTr("Not connected — awaiting active MAVLink link")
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
                        if (!root._hasTelemetry || !root.telemetry.linkActive || root.telemetry.telemetryStale) {
                            return qsTr("Pre-arm bitmask unavailable")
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
                    color: root._prearmBlocked ? VEGATheme.warningText : VEGATheme.textPrimary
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
                                onClicked: root.navigateToSection(blockerRow.modelData.sectionId)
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
                    text: (root._hasTelemetry && root.telemetry.armed) ? qsTr("Disarm Vehicle") : qsTr("Arm Vehicle")
                    primary: (root._hasTelemetry && root.telemetry.armed) || root._canNormalArm
                    enabled: root._hasTelemetry && root.telemetry.linkActive && !root.telemetry.telemetryStale &&
                             (root.telemetry.armed || root._canNormalArm)
                    onClicked: {
                        if (root.activeVehicle) {
                            const nextArm = !(root._hasTelemetry && root.telemetry.armed)
                            root.activeVehicle.sendMavCommand(root.activeVehicle.defaultComponentId(), 400, true,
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
                    enabled: root.activeVehicle !== null && root._hasTelemetry && root.telemetry.linkActive &&
                             !root.telemetry.telemetryStale && root.activeVehicle.flightModeSetAvailable
                    model: root.activeVehicle ? root.activeVehicle.flightModes : []
                    currentIndex: (root.activeVehicle && root.activeVehicle.flightModes)
                                      ? root.activeVehicle.flightModes.indexOf(root.activeVehicle.flightMode)
                                      : -1
                    onActivated: function(index) {
                        if (root.activeVehicle && index >= 0) {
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
