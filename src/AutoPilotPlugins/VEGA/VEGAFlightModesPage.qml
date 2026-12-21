pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls

VEGAPageShell {
    id: root
    objectName: "vegaFlightModes_root"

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
    readonly property var _modeChEntry: root._controller ? root._controller.entryForName("MODE_CH") : null
    readonly property int _modeCh: (root._modeChEntry && root._modeChEntry.presentOnVehicle)
                                       ? root._modeChEntry.confirmedValue
                                       : 0
    readonly property int _modeChPwm: (root._hasTelemetry && root.telemetry.rcTelemetryValid &&
                                       root._modeCh > 0 && root._modeCh <= root.telemetry.rcChannels.length)
                                          ? root.telemetry.rcChannels[root._modeCh - 1]
                                          : -1
    readonly property int _activeSlotIdx: {
        if (_modeChPwm <= 0) {
            return -1
        }
        if (_modeChPwm <= 1230) {
            return 0
        }
        if (_modeChPwm <= 1360) {
            return 1
        }
        if (_modeChPwm <= 1490) {
            return 2
        }
        if (_modeChPwm <= 1620) {
            return 3
        }
        if (_modeChPwm <= 1749) {
            return 4
        }
        return 5
    }
    readonly property var _slotBands: [
        "<= 1230 us",
        "1231–1360 us",
        "1361–1490 us",
        "1491–1620 us",
        "1621–1749 us",
        ">= 1750 us"
    ]
    readonly property var _slotParams: [
        "MODE_SLOT1",
        "MODE_SLOT2",
        "MODE_SLOT3",
        "MODE_SLOT4",
        "MODE_SLOT5",
        "MODE_SLOT6"
    ]

    function _modePrerequisiteLabel(modeId) {
        switch (modeId) {
        case 1:
        case 4:
            return qsTr("Requires: IMU + Barometer")
        case 2:
        case 3:
        case 5:
        case 7:
        case 8:
            return qsTr("Requires: IMU + Baro + GNSS 3D Fix")
        case 0:
        case 6:
        default:
            return qsTr("Requires: IMU")
        }
    }

    VEGAPageHeader {
        Layout.fillWidth: true
        title: qsTr("Flight Modes")
        description: qsTr("6-slot RC mode switch matrix, sensor prerequisites, and MAV_CMD_DO_SET_MODE (176) switching.")
    }

    VEGAPhaseNoticeBanner {
        Layout.fillWidth: true
        severity: "warning"
        title: qsTr("Mode Switching & Heading Caveat (MAG_SUPPORTED = 0)")
        message: qsTr("Firmware validates barometer (Alt Hold/Land) and GNSS 3D Fix (Loiter/RTL/Takeoff/Guided/Auto) before switching. Because MAG_SUPPORTED = 0, yaw relies on gyro/GPS course rather than a magnetometer.")
    }

    VEGACard {
        Layout.fillWidth: true
        title: qsTr("Reported Mode & Manual Switch (DO_SET_MODE 176)")
        subtitle: qsTr("HEARTBEAT base_mode/custom_mode and gated QGC command selector")

        VEGAKeyValueRow {
            objectName: "vegaFlightModes_modeValue"
            label: qsTr("Current reported mode and arm state")
            value: {
                if (root._hasTelemetry && root.telemetry.linkActive) {
                    return qsTr("%1 · %2").arg(root.telemetry.flightModeLabel).arg(root.telemetry.armed ? qsTr("Armed") : qsTr("Disarmed"))
                }
                if (root._hasCaps && root.capabilities.currentFlightModeLabel !== "") {
                    return root.capabilities.currentFlightModeLabel
                }
                return qsTr("Unknown")
            }
            detail: root._hasTelemetry
                        ? qsTr("HEARTBEAT base_mode=%1 · custom_mode=%2").arg(root.telemetry.baseMode).arg(root.telemetry.customMode)
                        : ""
            showDivider: true
        }

        VEGAKeyValueRow {
            label: qsTr("Mode switching capability")
            detail: root._hasCaps ? root.capabilities.flightModesDetail : ""
            showStatus: true
            statusState: root._hasCaps ? root.capabilities.flightModesState : VEGACapabilityModel.Unknown
            showDivider: true
        }

        VEGAKeyValueRow {
            label: qsTr("Last command acknowledgement")
            value: {
                if (!root._hasTelemetry || !root.telemetry.commandHistory || root.telemetry.commandHistory.length === 0) {
                    return qsTr("No mode command sent in this session")
                }
                for (let i = 0; i < root.telemetry.commandHistory.length; ++i) {
                    const item = root.telemetry.commandHistory[i]
                    if (item.commandId === 176) {
                        return qsTr("%1 · %2").arg(item.result).arg(item.detail)
                    }
                }
                return qsTr("No DO_SET_MODE (176) ACK yet")
            }
            valueColor: VEGATheme.textSecondary
            detail: qsTr("MAV_CMD_DO_SET_MODE (176) responses from firmware")
            showDivider: true
        }

        Flow {
            Layout.fillWidth: true
            spacing: VEGATheme.controlGap

            QGCComboBox {
                id: modeCombo
                objectName: "vegaFlightModes_modeSelect"
                Layout.preferredWidth: ScreenTools.defaultFontPixelWidth * 22
                enabled: root.activeVehicle !== null && root.activeVehicle.flightModeSetAvailable &&
                         root.activeVehicle.flightModes.length > 0 &&
                         root._hasTelemetry && root.telemetry.linkActive
                model: root.activeVehicle !== null ? root.activeVehicle.flightModes : []
                currentIndex: root.activeVehicle !== null
                              ? root.activeVehicle.flightModes.indexOf(root.activeVehicle.flightMode)
                              : -1
            }

            QGCButton {
                objectName: "vegaFlightModes_btnSwitchMode"
                text: qsTr("Switch Flight Mode")
                enabled: modeCombo.enabled && modeCombo.currentIndex >= 0
                onClicked: {
                    if (root.activeVehicle !== null && modeCombo.currentIndex >= 0) {
                        root.activeVehicle.flightMode = modeCombo.model[modeCombo.currentIndex]
                    }
                }
            }
        }
    }

    VEGACard {
        Layout.fillWidth: true
        title: qsTr("6-Slot RC Switch Matrix (MODE_CH & MODE_SLOT1..6)")
        subtitle: root._modeCh > 0
                      ? (root._modeChPwm > 0
                             ? qsTr("Monitoring CH%1: %2 us (Slot %3 active)").arg(root._modeCh).arg(root._modeChPwm).arg(root._activeSlotIdx + 1)
                             : qsTr("MODE_CH = CH%1 (awaiting live SBUS signal)").arg(root._modeCh))
                      : qsTr("MODE_CH = 0 (RC switch selection disabled)")

        VEGAParamRowEditor {
            Layout.fillWidth: true
            objectName: "vegaFlightModes_MODE_CH"
            parameterController: root._controller
            activeVehicle: root.activeVehicle
            paramName: "MODE_CH"
        }

        Repeater {
            model: root._slotParams

            ColumnLayout {
                id: slotRow
                required property string modelData
                required property int index
                readonly property var entry: root._controller ? root._controller.entryForName(slotRow.modelData) : null
                readonly property int modeId: (slotRow.entry && slotRow.entry.presentOnVehicle)
                                                  ? slotRow.entry.confirmedValue
                                                  : 0
                readonly property bool slotActive: root._activeSlotIdx === slotRow.index
                Layout.fillWidth: true
                spacing: ScreenTools.defaultFontPixelHeight * 0.15

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: slotHeaderRow.implicitHeight + 6
                    color: slotRow.slotActive ? VEGATheme.bgCardHeader : "transparent"
                    border.width: slotRow.slotActive ? 1 : 0
                    border.color: VEGATheme.accent
                    radius: ScreenTools.defaultBorderRadius

                    RowLayout {
                        id: slotHeaderRow
                        anchors.fill: parent
                        anchors.margins: 3

                        QGCLabel {
                            text: qsTr("Slot %1 (%2)%3")
                                      .arg(slotRow.index + 1)
                                      .arg(root._slotBands[slotRow.index])
                                      .arg(slotRow.slotActive ? qsTr(" · ACTIVE") : "")
                            color: slotRow.slotActive ? VEGATheme.accent : VEGATheme.textSecondary
                            font.pointSize: ScreenTools.smallFontPointSize
                            font.bold: slotRow.slotActive
                        }

                        Item { Layout.fillWidth: true }

                        QGCLabel {
                            text: root._modePrerequisiteLabel(slotRow.modeId)
                            color: VEGATheme.muted
                            font.pointSize: ScreenTools.smallFontPointSize
                        }
                    }
                }

                VEGAParamRowEditor {
                    Layout.fillWidth: true
                    objectName: "vegaFlightModes_" + slotRow.modelData
                    parameterController: root._controller
                    activeVehicle: root.activeVehicle
                    paramName: slotRow.modelData
                }
            }
        }
    }
}
