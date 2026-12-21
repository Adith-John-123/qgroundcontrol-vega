pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls

VEGAPageShell {
    id: root
    objectName: "vegaMotors_root"

    property var activeVehicle: null
    property var capabilities: null
    property var telemetry: null
    property var parameterController: null
    property var motorController: null

    readonly property bool _hasCaps: capabilities !== null
    readonly property var _controller: root.parameterController
                                         ? root.parameterController
                                         : (root.activeVehicle && root.activeVehicle.autopilotPlugin
                                                ? root.activeVehicle.autopilotPlugin.parameterController
                                                : null)
    readonly property var _motorCtrl: root.motorController
                                        ? root.motorController
                                        : (root.activeVehicle && root.activeVehicle.autopilotPlugin
                                               ? root.activeVehicle.autopilotPlugin.motorController
                                               : null)
    readonly property var _mapEntry: root._controller ? root._controller.entryForName("MOTOR_MAP") : null
    readonly property int _frameTypeValue: root._hasCaps ? root.capabilities.frameTypeValue : 1
    readonly property bool _canTest: root._motorCtrl !== null && root._motorCtrl.canTestMotors
    readonly property int _maxTestPct: root._motorCtrl !== null ? root._motorCtrl.maxTestPercent : 20

    // ARIES v3.0 datasheet p. 10, PWM0..PWM7
    readonly property var _pins: ["J2-5", "J2-3", "J2-1", "J1-10", "J1-9", "J3-3", "J3-2", "J3-1"]

    function _motorChannel(motor) {
        if (!root._mapEntry || !root._mapEntry.presentOnVehicle) {
            return motor & 7
        }
        return (root._mapEntry.confirmedValue >> (4 * motor)) & 7
    }

    function _motorPin(motor) {
        if (!root._mapEntry || !root._mapEntry.presentOnVehicle) {
            return qsTr("Unavailable")
        }
        const channel = root._motorChannel(motor)
        return qsTr("PWM%1 · %2").arg(channel).arg(root._pins[channel])
    }

    function _motorSpinLabel(motor) {
        if (root._frameTypeValue === 0) {
            // Quad Plus mixer (vehicle_control.c): M1 Front CCW, M2 Right CW, M3 Rear CCW, M4 Left CW
            return (motor === 0 || motor === 2) ? qsTr("CCW") : qsTr("CW")
        }
        // Quad X mixer (vehicle_control.c): M1 FR CW, M2 RR CCW, M3 RL CW, M4 FL CCW
        return (motor === 0 || motor === 2) ? qsTr("CW") : qsTr("CCW")
    }

    function _motorPosLabel(motor) {
        if (root._frameTypeValue === 0) {
            const labels = [qsTr("Front"), qsTr("Right"), qsTr("Rear"), qsTr("Left")]
            return labels[motor]
        }
        const labels = [qsTr("Front-Right"), qsTr("Rear-Right"), qsTr("Rear-Left"), qsTr("Front-Left")]
        return labels[motor]
    }

    Component.onCompleted: {
        if (root._motorCtrl) {
            root._motorCtrl.onPageActivated()
        }
    }

    Component.onDestruction: {
        if (root._motorCtrl) {
            root._motorCtrl.onPageDeactivated()
        }
    }

    VEGAPageHeader {
        Layout.fillWidth: true
        title: qsTr("Motors & Actuators")
        description: qsTr("Quad mixer geometry, PWM outputs, safety-interlocked bench motor test, and ESC configuration.")
    }

    VEGAPhaseNoticeBanner {
        objectName: "vegaMotors_capabilityBanner"
        Layout.fillWidth: true
        visible: !root._motorCtrl || !root._motorCtrl.pwmOperational || !root._motorCtrl.motorEnable
        severity: "warning"
        title: qsTr("Motor Output Path Currently Locked / Non-Operational")
        message: qsTr("PWM_OPERATIONAL = %1 · MOTOR_ENABLE = %2. Bench motor testing stays disabled until the firmware exposes an operational PWM timer path (PWM_OPERATIONAL = 1) and MOTOR_ENABLE is explicitly set to 1 with propellers removed.")
                     .arg((root._motorCtrl && root._motorCtrl.pwmOperational) ? 1 : 0)
                     .arg((root._motorCtrl && root._motorCtrl.motorEnable) ? 1 : 0)
    }

    // Critical prop-removal warning banner
    Rectangle {
        objectName: "vegaMotors_propBanner"
        Layout.fillWidth: true
        implicitHeight: warnCol.implicitHeight + VEGATheme.cardPadding * 1.15
        color: Qt.rgba(VEGATheme.errorText.r, VEGATheme.errorText.g, VEGATheme.errorText.b, 0.14)
        border.width: 2
        border.color: VEGATheme.errorText
        radius: ScreenTools.defaultBorderRadius * 2

        ColumnLayout {
            id: warnCol
            anchors.fill: parent
            anchors.margins: VEGATheme.cardPadding * 0.65
            spacing: VEGATheme.rowSpacing

            QGCLabel {
                Layout.fillWidth: true
                text: qsTr("WARNING: REMOVE ALL PROPELLERS BEFORE TESTING")
                color: VEGATheme.errorText
                font.pointSize: ScreenTools.defaultFontPointSize * 1.1
                font.bold: true
                wrapMode: Text.WordWrap
            }

            QGCLabel {
                Layout.fillWidth: true
                text: qsTr("MAV_CMD_DO_MOTOR_TEST spins ESC PWM outputs up to MOT_TEST_MAX_PCT (%1%, hard ceiling 25%). Verify propellers are physically removed, the airframe is restrained, and MOTOR_ENABLE is enabled before running any test.")
                          .arg(root._maxTestPct)
                color: VEGATheme.textPrimary
                font.pointSize: ScreenTools.smallFontPointSize
                wrapMode: Text.WordWrap
            }
        }
    }

    GridLayout {
        Layout.fillWidth: true
        columns: root.width >= VEGATheme.twoColBreakpoint ? 2 : 1
        columnSpacing: VEGATheme.gridGap
        rowSpacing: VEGATheme.sectionSpacing

        // Synced Quad Layout Diagram Card
        VEGACard {
            objectName: "vegaMotors_geometryCard"
            Layout.fillWidth: true
            Layout.fillHeight: root.width >= VEGATheme.twoColBreakpoint
            Layout.alignment: Qt.AlignTop
            title: root._frameTypeValue === 0 ? qsTr("Quad Plus Motor Layout") : qsTr("Quad X Motor Layout")
            subtitle: qsTr("Synced to FRAME_TYPE and MOTOR_MAP (%1)").arg(root._frameTypeValue === 0 ? qsTr("Plus = 0") : qsTr("X = 1"))

            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: ScreenTools.defaultFontPixelHeight * 15

                Canvas {
                    id: quadCanvas
                    anchors.fill: parent

                    readonly property int frameType: root._frameTypeValue
                    readonly property int activeMotorMap: root._mapEntry ? root._mapEntry.confirmedValue : 12816
                    readonly property color lineCol: VEGATheme.borderSubtle
                    readonly property color accentCol: VEGATheme.accent
                    readonly property color warnCol: VEGATheme.warningText
                    readonly property color fgCol: VEGATheme.textPrimary

                    onFrameTypeChanged: requestPaint()
                    onActiveMotorMapChanged: requestPaint()

                    onPaint: {
                        const ctx = getContext("2d")
                        ctx.reset()
                        ctx.clearRect(0, 0, width, height)

                        const cx = width / 2
                        const cy = height / 2
                        const arm = Math.min(width, height) * 0.30
                        const r = Math.max(18, arm * 0.36)

                        // Forward nose arrow
                        ctx.strokeStyle = accentCol
                        ctx.lineWidth = 2
                        ctx.beginPath()
                        ctx.moveTo(cx, cy - arm * 0.25)
                        ctx.lineTo(cx, cy - arm * 0.92)
                        ctx.moveTo(cx - 7, cy - arm * 0.78)
                        ctx.lineTo(cx, cy - arm * 0.92)
                        ctx.lineTo(cx + 7, cy - arm * 0.78)
                        ctx.stroke()

                        const angles = frameType === 0
                                           ? [-Math.PI / 2, 0, Math.PI / 2, Math.PI]
                                           : [-Math.PI / 4, Math.PI / 4, (3 * Math.PI) / 4, -(3 * Math.PI) / 4]

                        for (let m = 0; m < 4; ++m) {
                            const mx = cx + Math.cos(angles[m]) * arm
                            const my = cy + Math.sin(angles[m]) * arm
                            const isCw = (frameType === 0) ? (m === 1 || m === 3) : (m === 0 || m === 2)

                            ctx.strokeStyle = lineCol
                            ctx.lineWidth = 4
                            ctx.beginPath()
                            ctx.moveTo(cx, cy)
                            ctx.lineTo(mx, my)
                            ctx.stroke()

                            ctx.beginPath()
                            ctx.arc(mx, my, r, 0, 2 * Math.PI)
                            ctx.fillStyle = VEGATheme.bgInset
                            ctx.fill()
                            ctx.lineWidth = 2
                            ctx.strokeStyle = isCw ? accentCol : warnCol
                            ctx.stroke()

                            // Spin direction arc indicator
                            ctx.beginPath()
                            const startA = isCw ? -Math.PI * 0.8 : Math.PI * 0.8
                            const endA = isCw ? Math.PI * 0.45 : -Math.PI * 0.45
                            ctx.arc(mx, my, r * 0.65, startA, endA, !isCw)
                            ctx.strokeStyle = isCw ? accentCol : warnCol
                            ctx.lineWidth = 2
                            ctx.stroke()
                        }

                        // Center fuselage rectangle
                        const bodyW = r * 0.95
                        const bodyH = r * 1.2
                        ctx.fillStyle = VEGATheme.bgElevated
                        ctx.strokeStyle = accentCol
                        ctx.lineWidth = 2
                        ctx.fillRect(cx - bodyW / 2, cy - bodyH / 2, bodyW, bodyH)
                        ctx.strokeRect(cx - bodyW / 2, cy - bodyH / 2, bodyW, bodyH)
                    }
                }

                Repeater {
                    model: 4

                    Rectangle {
                        id: motorBadge
                        required property int index
                        readonly property real arm: Math.min(parent.width, parent.height) * 0.30
                        readonly property real angle: root._frameTypeValue === 0
                                                      ? [-Math.PI / 2, 0, Math.PI / 2, Math.PI][index]
                                                      : [-Math.PI / 4, Math.PI / 4, (3 * Math.PI) / 4, -(3 * Math.PI) / 4][index]

                        x: (parent.width / 2) + Math.cos(angle) * arm - width / 2
                        y: (parent.height / 2) + Math.sin(angle) * arm - height / 2
                        width: badgeCol.implicitWidth + 10
                        height: badgeCol.implicitHeight + 6
                        color: "transparent"

                        Column {
                            id: badgeCol
                            anchors.centerIn: parent
                            spacing: 1

                            QGCLabel {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: qsTr("M%1 (%2)").arg(motorBadge.index + 1).arg(root._motorSpinLabel(motorBadge.index))
                                font.pointSize: ScreenTools.smallFontPointSize
                                font.bold: true
                                color: VEGATheme.textPrimary
                            }

                            QGCLabel {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: qsTr("PWM%1").arg(root._motorChannel(motorBadge.index))
                                font.pointSize: ScreenTools.smallFontPointSize * 0.85
                                color: VEGATheme.textSecondary
                            }
                        }
                    }
                }
            }

            VEGAKeyValueRow {
                label: qsTr("ESC signal capability")
                detail: root._hasCaps ? root.capabilities.motorOutputDetail : qsTr("Awaiting SYS_STATUS")
                showStatus: true
                statusState: root._hasCaps ? root.capabilities.motorOutputState : VEGACapabilityModel.Unknown
                showDivider: false
            }
        }

        // Triple-Interlock Motor Test Card
        VEGACard {
            objectName: "vegaMotors_testCard"
            Layout.fillWidth: true
            Layout.fillHeight: root.width >= VEGATheme.twoColBreakpoint
            Layout.alignment: Qt.AlignTop
            title: qsTr("Bench Motor Test (Triple Interlock)")
            subtitle: qsTr("Requires Prop-Off check + Disarmed + MOTOR_ENABLE=1 + PWM_OPERATIONAL=1. Auto-resets on exit or arming.")

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: interlockCol.implicitHeight + VEGATheme.cardPadding * 0.7
                color: VEGATheme.bgInset
                border.width: 1
                border.color: (root._motorCtrl && root._motorCtrl.propConfirmed) ? VEGATheme.accent : VEGATheme.warningIndicator
                radius: ScreenTools.defaultBorderRadius

                ColumnLayout {
                    id: interlockCol
                    anchors.fill: parent
                    anchors.margins: VEGATheme.cardPadding * 0.45
                    spacing: VEGATheme.rowSpacing * 1.5

                    QGCCheckBox {
                        id: propConfirmBox
                        objectName: "vegaMotors_propConfirm"
                        Layout.fillWidth: true
                        text: qsTr("I confirm ALL propellers are removed and the frame is restrained (resets on tab exit/arm)")
                        enabled: root._motorCtrl !== null && !root._motorCtrl.armed && root._motorCtrl.linkActive
                        checked: root._motorCtrl ? root._motorCtrl.propConfirmed : false
                        onClicked: {
                            if (root._motorCtrl) {
                                root._motorCtrl.setPropConfirmed(checked)
                            }
                        }
                    }

                    QGCLabel {
                        objectName: "vegaMotors_interlockSummary"
                        Layout.fillWidth: true
                        text: root._motorCtrl
                                  ? qsTr("Locks: Prop-Off=%1 · Disarmed=%2 · MOTOR_ENABLE=%3 · PWM=%4")
                                        .arg(root._motorCtrl.propConfirmed ? qsTr("OK") : qsTr("LOCKED"))
                                        .arg(!root._motorCtrl.armed ? qsTr("OK") : qsTr("ARMED"))
                                        .arg(root._motorCtrl.motorEnable ? qsTr("ON") : qsTr("OFF"))
                                        .arg(root._motorCtrl.pwmOperational ? qsTr("OK") : qsTr("OFF"))
                                  : qsTr("Motor controller unavailable")
                        color: root._canTest ? VEGATheme.accent : VEGATheme.warningText
                        font.pointSize: ScreenTools.smallFontPointSize
                        font.bold: true
                        wrapMode: Text.WordWrap
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: VEGATheme.controlGap

                QGCLabel {
                    Layout.preferredWidth: VEGATheme.formLabelWidth * 0.85
                    text: qsTr("Test throttle")
                    color: VEGATheme.textSecondary
                }

                QGCSlider {
                    id: throttleSlider
                    objectName: "vegaMotors_throttleSlider"
                    Layout.fillWidth: true
                    from: 1
                    to: root._maxTestPct
                    stepSize: 1
                    value: root._motorCtrl ? root._motorCtrl.testPercent : 10
                    onMoved: {
                        if (root._motorCtrl) {
                            root._motorCtrl.setTestPercent(Math.round(value))
                        }
                    }
                }

                QGCLabel {
                    Layout.preferredWidth: ScreenTools.defaultFontPixelWidth * 8
                    text: qsTr("%1% (max %2%)").arg(Math.round(throttleSlider.value)).arg(root._maxTestPct)
                    color: VEGATheme.textPrimary
                    font.bold: true
                    horizontalAlignment: Text.AlignRight
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: VEGATheme.controlGap

                QGCLabel {
                    Layout.preferredWidth: VEGATheme.formLabelWidth * 0.85
                    text: qsTr("Duration")
                    color: VEGATheme.textSecondary
                }

                QGCComboBox {
                    objectName: "vegaMotors_durationCombo"
                    Layout.preferredWidth: ScreenTools.defaultFontPixelWidth * 14
                    model: [qsTr("1 second"), qsTr("2 seconds"), qsTr("3 seconds")]
                    currentIndex: root._motorCtrl ? Math.max(0, Math.min(2, root._motorCtrl.testSeconds - 1)) : 1
                    onActivated: function(idx) {
                        if (root._motorCtrl) {
                            root._motorCtrl.setTestSeconds(idx + 1)
                        }
                    }
                }

                QGCButton {
                    objectName: "vegaMotors_sequenceTest"
                    text: qsTr("Sequence M1-M4")
                    enabled: root._canTest
                    onClicked: {
                        if (root._motorCtrl) {
                            root._motorCtrl.runSequenceTest()
                        }
                    }
                }

                QGCButton {
                    objectName: "vegaMotors_stop"
                    text: qsTr("Stop All")
                    enabled: root._motorCtrl !== null && root._motorCtrl.linkActive
                    onClicked: {
                        if (root._motorCtrl) {
                            root._motorCtrl.stopAllMotors()
                        }
                    }
                }
            }

            Repeater {
                model: 4

                RowLayout {
                    id: motorRow
                    required property int index
                    Layout.fillWidth: true
                    spacing: VEGATheme.controlGap

                    QGCLabel {
                        Layout.fillWidth: true
                        text: qsTr("M%1 (%2 · %3) · %4")
                                  .arg(motorRow.index + 1)
                                  .arg(root._motorPosLabel(motorRow.index))
                                  .arg(root._motorSpinLabel(motorRow.index))
                                  .arg(root._motorPin(motorRow.index))
                        color: VEGATheme.textPrimary
                        wrapMode: Text.WordWrap
                    }

                    QGCButton {
                        objectName: "vegaMotors_test" + (motorRow.index + 1)
                        text: qsTr("Test M%1").arg(motorRow.index + 1)
                        enabled: root._canTest
                        onClicked: {
                            if (root._motorCtrl) {
                                root._motorCtrl.runMotorTest(motorRow.index + 1)
                            }
                        }
                    }
                }
            }

            QGCLabel {
                objectName: "vegaMotors_statusMessage"
                Layout.fillWidth: true
                visible: root._motorCtrl !== null && root._motorCtrl.statusMessage !== ""
                text: root._motorCtrl ? root._motorCtrl.statusMessage : ""
                color: VEGATheme.textSecondary
                font.pointSize: ScreenTools.smallFontPointSize
                wrapMode: Text.WordWrap
            }
        }
    }

    // Live SERVO_OUTPUT_RAW feedback card
    VEGACard {
        objectName: "vegaMotors_servoCard"
        Layout.fillWidth: true
        title: qsTr("Live SERVO_OUTPUT_RAW (PWM0–PWM7)")
        subtitle: qsTr("Real-time hardware timer pulse widths emitted by VEGA firmware")

        GridLayout {
            Layout.fillWidth: true
            columns: root.width >= VEGATheme.subgridBreakpoint ? 4 : 2
            columnSpacing: VEGATheme.gridGap
            rowSpacing: VEGATheme.cardBodySpacing

            Repeater {
                model: 8

                Rectangle {
                    id: pwmTile
                    required property int index
                    readonly property int pwmVal: (root.telemetry && root.telemetry.servoTelemetryValid &&
                                                   root.telemetry.servoOutputs.length > index)
                                                      ? root.telemetry.servoOutputs[index]
                                                      : -1
                    readonly property real fillRatio: pwmVal >= 800
                                                          ? Math.max(0.0, Math.min(1.0, (pwmVal - 900.0) / 1200.0))
                                                          : 0.0
                    Layout.fillWidth: true
                    implicitHeight: pwmCol.implicitHeight + VEGATheme.cardPadding * 0.7
                    color: VEGATheme.bgInset
                    border.width: 1
                    border.color: VEGATheme.borderDivider
                    radius: ScreenTools.defaultBorderRadius

                    ColumnLayout {
                        id: pwmCol
                        anchors.fill: parent
                        anchors.margins: VEGATheme.cardPadding * 0.4
                        spacing: VEGATheme.rowSpacing

                        RowLayout {
                            Layout.fillWidth: true
                            QGCLabel {
                                Layout.fillWidth: true
                                text: qsTr("PWM%1 (%2)").arg(pwmTile.index).arg(root._pins[pwmTile.index])
                                font.pointSize: ScreenTools.smallFontPointSize
                                font.bold: true
                            }
                            QGCLabel {
                                text: pwmTile.pwmVal >= 0 ? qsTr("%1 µs").arg(pwmTile.pwmVal) : qsTr("--")
                                font.pointSize: ScreenTools.smallFontPointSize
                                color: pwmTile.pwmVal > 1050 ? VEGATheme.accent : VEGATheme.textSecondary
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 6
                            radius: 3
                            color: VEGATheme.bgSecondary

                            Rectangle {
                                width: parent.width * pwmTile.fillRatio
                                height: parent.height
                                radius: 3
                                color: pwmTile.pwmVal > 1050 ? VEGATheme.accent : VEGATheme.borderSubtle
                            }
                        }
                    }
                }
            }
        }
    }

    // ESC Output & Mixer Parameter Card
    VEGACard {
        Layout.fillWidth: true
        title: qsTr("ESC Output & Mixer Parameters")
        subtitle: qsTr("Configure MOTOR_ENABLE, MOT_SPIN_ARM, MOT_TEST_MAX_PCT, PWM frequency, mapping, and pulse bounds")

        Repeater {
            model: [
                "MOTOR_ENABLE",
                "MOT_SPIN_ARM",
                "MOT_TEST_MAX_PCT",
                "MOTOR_PWM_HZ",
                "MOTOR_MAP",
                "MIX_IDLE_US",
                "MIX_MIN_US",
                "MIX_MAX_US"
            ]

            VEGAParamRowEditor {
                required property string modelData
                Layout.fillWidth: true
                objectName: "vegaMotors_" + modelData
                parameterController: root._controller
                activeVehicle: root.activeVehicle
                paramName: modelData
            }
        }
    }

    // ESC Calibration Card (honestly Disabled / Manual)
    VEGACard {
        objectName: "vegaMotors_escCalCard"
        Layout.fillWidth: true
        title: qsTr("ESC Endpoint Calibration")
        subtitle: qsTr("Disabled / Manual")
        showStatus: true
        statusState: VEGACapabilityModel.Unsupported
        statusLabel: qsTr("Disabled / Manual")

        QGCLabel {
            Layout.fillWidth: true
            text: qsTr("Automated all-at-once MAVLink ESC pass-through calibration is disabled in VEGA ARIES firmware. Configure MIX_MIN_US and MIX_MAX_US above to match your ESC endpoints or calibrate ESCs manually with propellers removed.")
            color: VEGATheme.textSecondary
            font.pointSize: ScreenTools.smallFontPointSize
            wrapMode: Text.WordWrap
        }
    }
}
