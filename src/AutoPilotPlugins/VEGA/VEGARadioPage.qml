pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls

VEGAPageShell {
    id: root
    objectName: "vegaRadio_root"

    property var activeVehicle: null
    property var capabilities: null
    property var telemetry: null
    property var parameterController: null
    property var calibrationController: null

    readonly property bool _hasCaps: root.capabilities !== null
    readonly property bool _hasTelemetry: root.telemetry !== null
    readonly property var _controller: root.parameterController
                                         ? root.parameterController
                                         : (root.activeVehicle && root.activeVehicle.autopilotPlugin
                                                ? root.activeVehicle.autopilotPlugin.parameterController
                                                : null)
    readonly property var _calCtrl: root.calibrationController
                                      ? root.calibrationController
                                      : (root.activeVehicle && root.activeVehicle.autopilotPlugin
                                             ? root.activeVehicle.autopilotPlugin.calibrationController
                                             : null)
    readonly property var _rcUartEntry: root._controller ? root._controller.entryForName("RC_UART") : null
    readonly property var _rcBaudEntry: root._controller ? root._controller.entryForName("RC_BAUD") : null
    readonly property var _rcEnableEntry: root._controller ? root._controller.entryForName("RC_ENABLE") : null
    readonly property bool _twoColRadio: root.width >= VEGATheme.twoColBreakpoint

    readonly property var _sbusPort: root._controller ? root._controller.entryForName("RC_PROTO_CAP") : null
    readonly property int _port: root._sbusPort && root._sbusPort.presentOnVehicle
                                 ? root._sbusPort.confirmedValue : -1
    readonly property int _state: root._hasTelemetry ? root.telemetry.sbusState : -1
    readonly property bool _fresh: root._hasTelemetry && root.telemetry.linkActive &&
                                   !root.telemetry.telemetryStale && root.telemetry.rcTelemetryValid
    readonly property bool _active: root._fresh && root.telemetry.rcRawCount > 0 &&
                                    (root._state === 1 || (root._port <= 0 && root._state < 0))
    readonly property bool _radioCalActive: root._calCtrl !== null && root._calCtrl.active &&
                                            root._calCtrl.calType === VEGACalibrationController.CalRadio
    readonly property bool _canCalibrateRadio: root._calCtrl !== null && root._calCtrl.canStart && root._active
    readonly property var _stateLabels: [
        qsTr("Waiting for receiver"), qsTr("Receiving"), qsTr("Frame lost"), qsTr("Receiver failsafe"),
        qsTr("Stale signal"), qsTr("Invalid frame"), qsTr("UART error"), qsTr("Checking signal")
    ]

    readonly property var _mapAndFilterParams: [
        "RC_MAP_ROLL",
        "RC_MAP_PITCH",
        "RC_MAP_THROTTLE",
        "RC_MAP_YAW",
        "RC_MAP_ARM",
        "RC_MAP_MODE",
        "RC1_REV",
        "RC2_REV",
        "RC3_REV",
        "RC4_REV",
        "RC_DEADZONE_US"
    ]

    readonly property var _auxChannels: [5, 6, 7, 8]

    VEGAPageHeader {
        Layout.fillWidth: true
        title: qsTr("Radio")
        description: qsTr("Live 16-channel SBUS telemetry, axis/reverse/deadzone parameters, and guided stick calibration.")
    }

    VEGAPhaseNoticeBanner {
        Layout.fillWidth: true
        severity: root._port === 0 ? "warning" : (root._active ? "healthy" : "info")
        title: root._port === 0
                   ? qsTr("SBUS Input Disabled in Current Firmware Build (RC_PROTO_CAP = 0)")
                   : qsTr("RC Normalization & Calibration Ready")
        message: root._port === 0
                     ? qsTr("The connected firmware does not enable an SBUS UART port (RC_PROTO_CAP = 0), so RC channels are reported as unavailable (UINT16_MAX). Flash an SBUS-enabled build with verified external inverter wiring to receive live channels.")
                     : qsTr("SBUS channel values normalize through RC_MAP_*, RC1..4_{MIN,MAX,TRIM,REV}, and RC_DEADZONE_US with FS_RC_MS link-loss detection. Start calibration locks arming (PREARM_MSK CALIB) while recording min/max/trim bounds.")
    }

    GridLayout {
        Layout.fillWidth: true
        columns: root._twoColRadio ? 2 : 1
        columnSpacing: VEGATheme.gridGap
        rowSpacing: VEGATheme.sectionSpacing

        VEGACard {
            Layout.fillWidth: true
            Layout.fillHeight: root._twoColRadio
            Layout.alignment: Qt.AlignTop
            title: qsTr("Receiver Input & Failsafe Link")
            subtitle: qsTr("SBUS hardware port and live link state")

            VEGAKeyValueRow {
                label: qsTr("SBUS input")
                value: root._port > 0 ? qsTr("UART%1 RX").arg(root._port)
                                       : (root._port === 0 ? qsTr("Disabled") : qsTr("Waiting for parameters"))
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("Serial format")
                value: root._port > 0 ? qsTr("100000 baud, 8E2") : qsTr("Unavailable")
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("Receiver state")
                valueObjectName: "vegaRadio_sbusStatus"
                value: {
                    if (root._port === 0) {
                        return qsTr("Unsupported / disabled (RC_PROTO_CAP = 0)")
                    }
                    if (!root._fresh) {
                        return qsTr("No fresh data / RC lost")
                    }
                    if (root._state === 1 && !root._active) {
                        return qsTr("Waiting for channels")
                    }
                    return root._state >= 0 ? root._stateLabels[root._state] : qsTr("Unavailable")
                }
                valueColor: root._active ? VEGATheme.statusHealthy
                                         : (root._port === 0 ? VEGATheme.statusNeutral : VEGATheme.statusWarning)
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("Aux Switch Channels (CH5–CH8)")
                value: {
                    if (!root._active) {
                        return qsTr("No signal")
                    }
                    let parts = []
                    for (let i = 0; i < root._auxChannels.length; ++i) {
                        const chNum = root._auxChannels[i]
                        const val = chNum <= root.telemetry.rcChannels.length
                                        ? root.telemetry.rcChannels[chNum - 1]
                                        : -1
                        parts.push("CH" + chNum + ":" + (val > 0 ? val : "--"))
                    }
                    return parts.join(" · ")
                }
                showDivider: false
            }

            QGCLabel {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: VEGATheme.textSecondary
                text: root._port === 1
                          ? qsTr("UART1 is assigned to SBUS.")
                          : qsTr("Ensure Roll, Pitch, Throttle, and Yaw are uniquely mapped before running calibration.")
            }
        }

        VEGACard {
            Layout.fillWidth: true
            Layout.fillHeight: root._twoColRadio
            Layout.alignment: Qt.AlignTop
            title: qsTr("16-Channel Live Monitor (800–2200 us)")
            subtitle: qsTr("Channel values in microseconds")

            VEGAKeyValueRow {
                label: qsTr("Active channels")
                valueObjectName: "vegaRadio_channelCountValue"
                value: root._fresh ? String(root._active ? root.telemetry.rcRawCount : 0) : qsTr("0")
                labelColumnWidth: Math.round(ScreenTools.defaultFontPixelWidth * 18)
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("Receiver RSSI")
                valueObjectName: "vegaRadio_rssiValue"
                value: {
                    if (!root._hasTelemetry || !root.telemetry.rcTelemetryValid) {
                        return qsTr("Unavailable")
                    }
                    return root.telemetry.rcRssiAvailable
                               ? qsTr("%1%").arg(root.telemetry.rcRssiRaw)
                               : qsTr("Unavailable (255)")
                }
                valueColor: (root._hasTelemetry && root.telemetry.rcTelemetryValid && root.telemetry.rcRssiAvailable)
                                ? VEGATheme.textPrimary
                                : VEGATheme.muted
                labelColumnWidth: Math.round(ScreenTools.defaultFontPixelWidth * 18)
                showDivider: true
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: ScreenTools.defaultFontPixelHeight * 0.22

                Repeater {
                    model: 16

                    RowLayout {
                        id: channelRow
                        required property int index
                        readonly property int pulse: root._active && index < root.telemetry.rcChannels.length
                                                     ? root.telemetry.rcChannels[index]
                                                     : -1
                        Layout.fillWidth: true
                        spacing: ScreenTools.defaultFontPixelWidth * 0.6

                        QGCLabel {
                            Layout.preferredWidth: ScreenTools.defaultFontPixelWidth * 4.5
                            text: qsTr("CH%1").arg(channelRow.index + 1)
                            color: VEGATheme.textSecondary
                            font.pointSize: ScreenTools.smallFontPointSize
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: Math.max(5, Math.round(ScreenTools.defaultFontPixelHeight * 0.34))
                            color: VEGATheme.bgInset
                            border.width: 1
                            border.color: VEGATheme.borderDivider
                            radius: 1

                            Rectangle {
                                height: parent.height
                                width: parent.width * Math.max(0, Math.min(1, (channelRow.pulse - 800) / 1400))
                                color: VEGATheme.accent
                            }
                        }

                        QGCLabel {
                            Layout.preferredWidth: ScreenTools.defaultFontPixelWidth * 4
                            objectName: "vegaRadio_channel_" + (channelRow.index + 1)
                            text: channelRow.pulse > 0 ? String(channelRow.pulse) : "--"
                            color: VEGATheme.muted
                            font.pointSize: ScreenTools.smallFontPointSize
                            horizontalAlignment: Text.AlignRight
                        }
                    }
                }
            }
        }
    }

    VEGACard {
        Layout.fillWidth: true
        title: qsTr("Stick & Switch Calibration Wizard")
        subtitle: qsTr("Captures RC1..4 min/max/trim (span >= 400 us) while PREARM_MSK CALIB is latched")

        Flow {
            Layout.fillWidth: true
            spacing: VEGATheme.controlGap

            QGCButton {
                objectName: "vegaRadio_btnCalibrate"
                text: qsTr("Calibrate Radio")
                enabled: root._canCalibrateRadio
                onClicked: {
                    if (root._calCtrl) {
                        root._calCtrl.startRadioCalibration()
                    }
                }
            }

            QGCButton {
                objectName: "vegaRadio_btnSaveCal"
                visible: root._radioCalActive
                enabled: root._radioCalActive && root._calCtrl.radioRangeValid && root._calCtrl.rcMapUnique
                text: qsTr("Center Sticks & Save to RAM")
                onClicked: {
                    if (root._calCtrl) {
                        root._calCtrl.captureRadioTrimAndFinish()
                    }
                }
            }

            QGCButton {
                objectName: "vegaRadio_btnCancelCal"
                visible: root._radioCalActive
                text: qsTr("Cancel Calibration")
                onClicked: {
                    if (root._calCtrl) {
                        root._calCtrl.cancelCalibration()
                    }
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            visible: root._radioCalActive || (root._calCtrl !== null &&
                     root._calCtrl.calType === VEGACalibrationController.CalRadio &&
                     root._calCtrl.phaseState !== VEGACalibrationController.Idle)
            spacing: VEGATheme.rowSpacing

            QGCLabel {
                Layout.fillWidth: true
                text: root._calCtrl && root._calCtrl.errorText !== ""
                          ? root._calCtrl.errorText
                          : (root._calCtrl ? root._calCtrl.instructionText : "")
                color: (root._calCtrl && root._calCtrl.errorText !== "") ? VEGATheme.badgeFailFg : VEGATheme.textPrimary
                font.bold: true
                wrapMode: Text.WordWrap
            }

            Repeater {
                model: 4

                VEGAKeyValueRow {
                    id: rcCapRow
                    required property int index
                    readonly property int minV: root._calCtrl ? root._calCtrl.radioMinUs[rcCapRow.index] : 2200
                    readonly property int trimV: root._calCtrl ? root._calCtrl.radioTrimUs[rcCapRow.index] : 1500
                    readonly property int maxV: root._calCtrl ? root._calCtrl.radioMaxUs[rcCapRow.index] : 800
                    readonly property int spanV: maxV - minV
                    label: qsTr("RC%1 Capture (min / trim / max)").arg(rcCapRow.index + 1)
                    value: qsTr("%1 / %2 / %3 us (span %4 us)").arg(minV).arg(trimV).arg(maxV).arg(spanV)
                    valueColor: (spanV >= 400 && minV < trimV && trimV < maxV)
                                    ? VEGATheme.badgePassFg
                                    : VEGATheme.textSecondary
                    showDivider: rcCapRow.index < 3
                }
            }
        }
    }

    VEGACard {
        Layout.fillWidth: true
        title: qsTr("Channel Mapping, Reverse & Deadzone")
        subtitle: qsTr("RC_MAP_* unique axis routing, channel inversion (RC1..4_REV), and center deadzone")

        Repeater {
            model: root._mapAndFilterParams

            ColumnLayout {
                id: mapRow
                required property string modelData
                readonly property var entry: root._controller ? root._controller.entryForName(mapRow.modelData) : null
                readonly property int channel: mapRow.entry && mapRow.entry.presentOnVehicle &&
                                               mapRow.modelData.indexOf("RC_MAP_") === 0
                                               ? mapRow.entry.confirmedValue
                                               : 0
                Layout.fillWidth: true
                spacing: VEGATheme.rowSpacing

                VEGAParamRowEditor {
                    Layout.fillWidth: true
                    objectName: "vegaRadio_" + mapRow.modelData
                    parameterController: root._controller
                    activeVehicle: root.activeVehicle
                    paramName: mapRow.modelData
                }

                QGCLabel {
                    visible: mapRow.channel > 0
                    text: root._active && mapRow.channel <= root.telemetry.rcChannels.length
                              ? qsTr("CH%1 live: %2 us").arg(mapRow.channel).arg(root.telemetry.rcChannels[mapRow.channel - 1])
                              : qsTr("CH%1 live: no signal").arg(mapRow.channel)
                    color: VEGATheme.muted
                    font.pointSize: ScreenTools.smallFontPointSize
                }
            }
        }
    }

    VEGACard {
        Layout.fillWidth: true
        title: qsTr("Radio Telemetry Port")
        subtitle: root._hasCaps
                      ? root.capabilities.rcTelemetryPortDetail
                      : qsTr("RC_UART, RC_BAUD and RC_ENABLE describe the secondary MAVLink port")

        GridLayout {
            Layout.fillWidth: true
            columns: root.width >= VEGATheme.subgridBreakpoint ? 2 : 1
            columnSpacing: VEGATheme.gridGap
            rowSpacing: VEGATheme.cardBodySpacing

            VEGAKeyValueRow {
                label: qsTr("RC_UART")
                value: (root._rcUartEntry && root._rcUartEntry.presentOnVehicle)
                           ? root._rcUartEntry.confirmedDisplayValue
                           : qsTr("Unavailable")
                detail: root._rcUartEntry ? root._rcUartEntry.shortDescription : ""
                labelColumnWidth: Math.round(ScreenTools.defaultFontPixelWidth * 16)
                showDivider: true
            }

            VEGAKeyValueRow {
                objectName: "vegaRadio_uart2PortValue"
                label: qsTr("UART2 port")
                value: (root._rcUartEntry && root._rcUartEntry.presentOnVehicle)
                           ? root._rcUartEntry.confirmedDisplayValue
                           : qsTr("Unavailable")
                labelColumnWidth: Math.round(ScreenTools.defaultFontPixelWidth * 16)
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("RC_BAUD")
                value: (root._rcBaudEntry && root._rcBaudEntry.presentOnVehicle)
                           ? root._rcBaudEntry.confirmedDisplayValue
                           : qsTr("Unavailable")
                detail: root._rcBaudEntry ? root._rcBaudEntry.shortDescription : ""
                labelColumnWidth: Math.round(ScreenTools.defaultFontPixelWidth * 16)
                showDivider: true
            }

            VEGAKeyValueRow {
                objectName: "vegaRadio_uart2BaudValue"
                label: qsTr("UART2 baud")
                value: (root._rcBaudEntry && root._rcBaudEntry.presentOnVehicle)
                           ? root._rcBaudEntry.confirmedDisplayValue
                           : qsTr("Unavailable")
                labelColumnWidth: Math.round(ScreenTools.defaultFontPixelWidth * 16)
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("RC_ENABLE")
                value: (root._rcEnableEntry && root._rcEnableEntry.presentOnVehicle)
                           ? root._rcEnableEntry.confirmedDisplayValue
                           : qsTr("Unavailable")
                detail: root._rcEnableEntry ? root._rcEnableEntry.shortDescription : ""
                labelColumnWidth: Math.round(ScreenTools.defaultFontPixelWidth * 16)
                showDivider: false
            }

            VEGAKeyValueRow {
                objectName: "vegaRadio_uart2EnableValue"
                label: qsTr("Secondary MAVLink flag")
                value: (root._rcEnableEntry && root._rcEnableEntry.presentOnVehicle)
                           ? root._rcEnableEntry.confirmedDisplayValue
                           : qsTr("Unavailable")
                labelColumnWidth: Math.round(ScreenTools.defaultFontPixelWidth * 16)
                showDivider: false
            }
        }
    }
}
