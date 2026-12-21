pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls

VEGAPageShell {
    id: root
    objectName: "vegaSafety_root"

    signal navigateToSection(string sectionId)

    property var activeVehicle: null
    property var capabilities: null
    property var telemetry: null
    property var parameterController: null

    readonly property bool _hasCaps: root.capabilities !== null
    readonly property bool _hasTelemetry: root.telemetry !== null
    readonly property var _controller: root.parameterController
                                         ? root.parameterController
                                         : (root.activeVehicle && root.activeVehicle.autopilotPlugin
                                                ? root.activeVehicle.autopilotPlugin.parameterController
                                                : null)
    readonly property var _healthPollEntry: root._controller ? root._controller.entryForName("HEALTH_POLL_MS") : null
    readonly property bool _fenceCapSupported: root._hasCaps && root.capabilities.missionFenceSupported
    readonly property bool _twoColSafety: root.width >= VEGATheme.twoColBreakpoint

    readonly property var _failsafeParams: [
        "FS_RC_MS",
        "FS_RC_ACT",
        "FS_GCS_MS",
        "FS_GCS_ACT",
        "BATT_FS_LOW_ACT",
        "BATT_FS_CRT_ACT"
    ]

    readonly property var _fenceParams: [
        "FENCE_ENABLE",
        "FENCE_ALT_M",
        "FENCE_RAD_M",
        "FENCE_ACT"
    ]

    VEGAPageHeader {
        Layout.fillWidth: true
        title: qsTr("Safety")
        description: qsTr("Live Pre-Arm blockers with fix jump links, failsafe matrix, cylindrical geofence, and system health.")
    }

    VEGAPhaseNoticeBanner {
        Layout.fillWidth: true
        severity: "info"
        title: qsTr("Failsafe & Geofence Evaluation Active (Motor Output Gated)")
        message: qsTr("Firmware evaluates RC loss (FS_RC_MS), GCS heartbeat loss (FS_GCS_MS), battery thresholds (BATT_FS_*), and cylindrical geofence limits (FENCE_*). Arming and ESC PWM outputs remain blocked unless MOTOR_ENABLE = 1, FLIGHT_UNLOCK = 1, and PREARM_MSK = 0x0000.")
    }

    VEGACard {
        Layout.fillWidth: true
        title: qsTr("Pre-Arm Blockers (PREARM_MSK)")
        subtitle: (root._hasTelemetry && root.telemetry.prearmMaskValid)
                      ? qsTr("%1 active blocker(s) reported by firmware").arg(root.telemetry.prearmBlockers.length)
                      : qsTr("Awaiting NAMED_VALUE_INT PREARM_MSK telemetry")

        QGCLabel {
            Layout.fillWidth: true
            visible: !root._hasTelemetry || !root.telemetry.prearmMaskValid ||
                     root.telemetry.prearmBlockers.length === 0
            text: (root._hasTelemetry && root.telemetry.prearmMaskValid)
                      ? qsTr("No active PREARM_MSK hardware or configuration blockers.")
                      : qsTr("No PREARM_MSK telemetry received.")
            color: VEGATheme.textSecondary
            wrapMode: Text.WordWrap
        }

        Repeater {
            model: (root._hasTelemetry && root.telemetry.prearmMaskValid) ? root.telemetry.prearmBlockers : []

            RowLayout {
                id: blockerRow
                required property var modelData
                Layout.fillWidth: true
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
                                  ? qsTr("Subsystem: %1 — %2").arg(blockerRow.modelData.subsystem).arg(blockerRow.modelData.why)
                                  : blockerRow.modelData.detail
                        color: VEGATheme.textSecondary
                        font.pointSize: ScreenTools.smallFontPointSize
                        wrapMode: Text.WordWrap
                    }

                    QGCLabel {
                        Layout.fillWidth: true
                        visible: blockerRow.modelData.action !== undefined && blockerRow.modelData.action !== ""
                        text: qsTr("Resolution: %1").arg(blockerRow.modelData.action)
                        color: VEGATheme.muted
                        font.pointSize: ScreenTools.smallFontPointSize
                        wrapMode: Text.WordWrap
                    }
                }

                QGCButton {
                    text: qsTr("Open %1").arg(blockerRow.modelData.sectionId)
                    enabled: blockerRow.modelData.sectionId !== ""
                    onClicked: root.navigateToSection(blockerRow.modelData.sectionId)
                }
            }
        }
    }

    GridLayout {
        Layout.fillWidth: true
        columns: root._twoColSafety ? 2 : 1
        columnSpacing: VEGATheme.gridGap
        rowSpacing: VEGATheme.sectionSpacing

        VEGACard {
            Layout.fillWidth: true
            Layout.fillHeight: root._twoColSafety
            Layout.alignment: Qt.AlignTop
            title: qsTr("Failsafe Matrix")
            subtitle: qsTr("Autonomous RC loss, GCS timeout, and battery failsafe actions")

            Repeater {
                model: root._failsafeParams

                VEGAParamRowEditor {
                    required property string modelData
                    objectName: "vegaSafety_" + modelData
                    Layout.fillWidth: true
                    parameterController: root._controller
                    activeVehicle: root.activeVehicle
                    paramName: modelData
                }
            }
        }

        VEGACard {
            objectName: "vegaSafety_geofenceCard"
            Layout.fillWidth: true
            Layout.fillHeight: root._twoColSafety
            Layout.alignment: Qt.AlignTop
            title: qsTr("Circular Geofence")
            subtitle: root._fenceCapSupported
                          ? qsTr("MAV_PROTOCOL_CAPABILITY_MISSION_FENCE (16384) active")
                          : qsTr("Awaiting AUTOPILOT_VERSION MISSION_FENCE capability")

            Repeater {
                model: root._fenceParams

                VEGAParamRowEditor {
                    required property string modelData
                    objectName: "vegaSafety_" + modelData
                    Layout.fillWidth: true
                    enabled: root._fenceCapSupported
                    parameterController: root._controller
                    activeVehicle: root.activeVehicle
                    paramName: modelData
                }
            }

            VEGAKeyValueRow {
                label: qsTr("Geofence capability")
                detail: root._fenceCapSupported
                            ? qsTr("Firmware advertises MISSION_FENCE (16384) and evaluates altitude/radius breach.")
                            : qsTr("Geofence capability not advertised.")
                showStatus: true
                statusState: root._fenceCapSupported
                                ? VEGACapabilityModel.Supported
                                : VEGACapabilityModel.Unsupported
                showDivider: false
            }
        }
    }

    VEGACard {
        Layout.fillWidth: true
        title: qsTr("Live System Health")
        subtitle: qsTr("HEARTBEAT system_status, SYS_HLTH, CPU/RAM metrics, and task timings")
        showStatus: true
        statusObjectName: "vegaSafety_sysHealthBadge"
        statusState: root._hasCaps ? root.capabilities.sysHealthState : VEGACapabilityModel.Unknown
        statusLabel: (root._hasTelemetry && root.telemetry.sysHealthValid) ? root.telemetry.sysHealthLabel : ""

        VEGAKeyValueRow {
            label: qsTr("Overall firmware health")
            value: root._hasCaps ? root.capabilities.sysHealthDetail : qsTr("Awaiting HEARTBEAT")
            showDivider: true
        }

        GridLayout {
            Layout.fillWidth: true
            columns: root.width >= VEGATheme.subgridBreakpoint ? 2 : 1
            columnSpacing: VEGATheme.gridGap
            rowSpacing: VEGATheme.cardBodySpacing

            VEGAKeyValueRow {
                label: qsTr("HEARTBEAT system_status")
                valueObjectName: "vegaSafety_systemStatusValue"
                value: (root._hasTelemetry && root.telemetry.sysStatusValid)
                           ? root.telemetry.systemStatusLabel
                           : qsTr("Unavailable")
                valueColor: (root._hasTelemetry && root.telemetry.sysStatusValid)
                                ? VEGATheme.textPrimary
                                : VEGATheme.muted
                labelColumnWidth: Math.round(ScreenTools.defaultFontPixelWidth * 18)
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("CPU utilization")
                valueObjectName: "vegaSafety_cpuPctValue"
                value: {
                    if (!root._hasTelemetry) {
                        return qsTr("Unavailable")
                    }
                    if (root.telemetry.cpuPctValid) {
                        return root.telemetry.cpuPeakPctValid
                                   ? qsTr("%1% (peak %2%)")
                                         .arg(root.telemetry.cpuPct.toFixed(1))
                                         .arg(root.telemetry.cpuPeakPct.toFixed(1))
                                   : qsTr("%1%").arg(root.telemetry.cpuPct.toFixed(1))
                    }
                    if (root.telemetry.sysStatusValid) {
                        return qsTr("%1%").arg(root.telemetry.cpuLoadPct.toFixed(1))
                    }
                    return qsTr("Unavailable")
                }
                valueColor: (root._hasTelemetry && (root.telemetry.cpuPctValid || root.telemetry.sysStatusValid))
                                ? VEGATheme.textPrimary
                                : VEGATheme.muted
                labelColumnWidth: Math.round(ScreenTools.defaultFontPixelWidth * 18)
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("RAM / stack peak")
                valueObjectName: "vegaSafety_ramPctValue"
                value: {
                    if (!root._hasTelemetry || !root.telemetry.ramPctValid) {
                        return qsTr("Unavailable")
                    }
                    return root.telemetry.stackPeakValid
                               ? qsTr("%1% · %2 B")
                                     .arg(root.telemetry.ramPct.toFixed(1))
                                     .arg(root.telemetry.stackPeakBytes.toFixed(0))
                               : qsTr("%1%").arg(root.telemetry.ramPct.toFixed(1))
                }
                valueColor: (root._hasTelemetry && root.telemetry.ramPctValid)
                                ? VEGATheme.textPrimary
                                : VEGATheme.muted
                labelColumnWidth: Math.round(ScreenTools.defaultFontPixelWidth * 18)
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("Control loop / task maximum")
                valueObjectName: "vegaSafety_loopHzValue"
                value: {
                    if (!root._hasTelemetry || !root.telemetry.loopHzValid) {
                        return qsTr("Unavailable")
                    }
                    return root.telemetry.taskMaxValid
                               ? qsTr("%1 Hz · %2 µs")
                                     .arg(root.telemetry.loopHz.toFixed(0))
                                     .arg(root.telemetry.taskMaxUs.toFixed(0))
                               : qsTr("%1 Hz").arg(root.telemetry.loopHz.toFixed(0))
                }
                valueColor: (root._hasTelemetry && root.telemetry.loopHzValid)
                                ? VEGATheme.textPrimary
                                : VEGATheme.muted
                labelColumnWidth: Math.round(ScreenTools.defaultFontPixelWidth * 18)
                showDivider: true
            }
        }

        VEGAKeyValueRow {
            label: qsTr("MAVLink comm drops / errors")
            value: (root._hasTelemetry && root.telemetry.sysStatusValid)
                       ? qsTr("%1% drop · %2 errors")
                             .arg(root.telemetry.commDropRatePct.toFixed(2))
                             .arg(root.telemetry.commErrors)
                       : qsTr("Unavailable")
            detail: (root._healthPollEntry && root._healthPollEntry.presentOnVehicle)
                        ? qsTr("HEALTH_POLL_MS = %1 (read-only)").arg(root._healthPollEntry.confirmedDisplayValue)
                        : qsTr("HEALTH_POLL_MS unavailable")
            showDivider: false
        }
    }

    VEGACard {
        Layout.fillWidth: true
        title: qsTr("Diagnostic Log")
        subtitle: qsTr("Recent STATUSTEXT health events (maximum 12)")

        RowLayout {
            Layout.fillWidth: true
            spacing: VEGATheme.controlGap

            QGCLabel {
                Layout.fillWidth: true
                text: root._hasTelemetry
                          ? qsTr("%1 event(s) captured").arg(root.telemetry.healthLogCount)
                          : qsTr("No telemetry model")
                color: VEGATheme.textSecondary
                font.pointSize: ScreenTools.smallFontPointSize
            }

            QGCButton {
                objectName: "vegaSafety_clearLogBtn"
                text: qsTr("Clear")
                enabled: root._hasTelemetry && root.telemetry.healthLogCount > 0
                onClicked: {
                    if (root.telemetry) {
                        root.telemetry.clearHealthLog()
                    }
                }
            }
        }

        ColumnLayout {
            objectName: "vegaSafety_diagLogList"
            Layout.fillWidth: true
            spacing: ScreenTools.defaultFontPixelHeight * 0.25

            QGCLabel {
                Layout.fillWidth: true
                visible: !root._hasTelemetry || root.telemetry.healthLogCount === 0
                text: qsTr("No STATUSTEXT events recorded in this session.")
                color: VEGATheme.muted
                font.pointSize: ScreenTools.smallFontPointSize
                wrapMode: Text.WordWrap
            }

            Repeater {
                model: root._hasTelemetry ? root.telemetry.healthLog : []

                ColumnLayout {
                    id: logEntry
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: ScreenTools.defaultFontPixelHeight * 0.12

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 1
                        color: VEGATheme.borderDivider
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: ScreenTools.defaultFontPixelWidth * 0.6

                        QGCLabel {
                            text: logEntry.modelData.severityLabel
                            color: logEntry.modelData.isCritical
                                       ? VEGATheme.statusFault
                                       : (logEntry.modelData.isWarning
                                              ? VEGATheme.statusWarning
                                              : VEGATheme.textSecondary)
                            font.pointSize: ScreenTools.smallFontPointSize
                            font.bold: true
                        }

                        Item { Layout.fillWidth: true }

                        QGCLabel {
                            text: logEntry.modelData.timestamp
                            color: VEGATheme.muted
                            font.pointSize: ScreenTools.smallFontPointSize
                        }
                    }

                    QGCLabel {
                        Layout.fillWidth: true
                        text: logEntry.modelData.text
                        color: VEGATheme.textPrimary
                        font.pointSize: ScreenTools.smallFontPointSize
                        wrapMode: Text.WordWrap
                    }
                }
            }
        }
    }

    VEGACard {
        Layout.fillWidth: true
        title: qsTr("Arming Interlock Verification")
        subtitle: qsTr("MOTOR_ENABLE and FLIGHT_UNLOCK default to 0 (RAM-writable); firmware always enforces pre-arm checks")

        RowLayout {
            Layout.fillWidth: true
            spacing: VEGATheme.controlGap

            QGCTextField {
                id: overrideField
                objectName: "vegaSafety_overrideInput"
                Layout.preferredWidth: ScreenTools.defaultFontPixelWidth * 22
                placeholderText: qsTr("Type OVERRIDE to enable test")
            }

            QGCButton {
                objectName: "vegaSafety_btnOverrideAck"
                text: qsTr("Test Arm Request (Firmware-Gated)")
                enabled: overrideField.text.trim() === "OVERRIDE"
                onClicked: {
                    if (root.activeVehicle) {
                        root.activeVehicle.sendMavCommand(root.activeVehicle.defaultComponentId(),
                                                          400 /* MAV_CMD_COMPONENT_ARM_DISARM */, true, 1.0)
                    }
                    overrideField.text = ""
                }
            }

            QGCButton {
                objectName: "vegaSafety_btnTestArm"
                text: qsTr("Arm / Disarm Test")
                enabled: false
            }

            QGCButton {
                objectName: "vegaSafety_saveFlashBtn"
                visible: root._controller !== null && root._controller.flashDirtyCount > 0
                enabled: root._controller !== null && root._controller.canSaveToFlash
                text: qsTr("Save Safety Changes to Flash")
                onClicked: {
                    if (root._controller) {
                        root._controller.saveParametersToFlash()
                    }
                }
            }
        }
    }
}
