pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls

VEGAPageShell {
    id: root
    objectName: "vegaFrame_root"

    property var activeVehicle: null
    property var capabilities: null
    property var telemetry: null
    property var parameterController: null

    readonly property var _controller: root.parameterController
                                         ? root.parameterController
                                         : (root.activeVehicle && root.activeVehicle.autopilotPlugin
                                                ? root.activeVehicle.autopilotPlugin.parameterController
                                                : null)
    readonly property var _frameClassEntry: root._controller ? root._controller.entryForName("FRAME_CLASS") : null
    readonly property var _frameTypeEntry: root._controller ? root._controller.entryForName("FRAME_TYPE") : null
    readonly property var _brdRotEntry: root._controller ? root._controller.entryForName("BRD_ROT") : null
    readonly property bool _hasCaps: root.capabilities !== null
    readonly property bool _hasTelemetry: root.telemetry !== null
    readonly property bool _paramsConfirmed: root._hasCaps &&
                                             root.capabilities.frameParamState === VEGACapabilityModel.Available

    readonly property int _confirmedType: root._frameTypeEntry && root._frameTypeEntry.presentOnVehicle
                                              ? root._frameTypeEntry.confirmedValue
                                              : (root._paramsConfirmed ? root.capabilities.frameTypeValue : -1)
    readonly property int _draftType: root._frameTypeEntry
                                          ? Number(root._frameTypeEntry.draftText)
                                          : root._confirmedType
    readonly property int _confirmedRot: root._brdRotEntry && root._brdRotEntry.presentOnVehicle
                                             ? root._brdRotEntry.confirmedValue
                                             : 0
    readonly property int _draftRot: root._brdRotEntry
                                         ? Number(root._brdRotEntry.draftText)
                                         : root._confirmedRot
    readonly property bool _canEditFrame: root._controller !== null &&
                                          root._frameTypeEntry !== null &&
                                          root._frameTypeEntry.presentOnVehicle &&
                                          !root._controller.writeInProgress
    readonly property bool _canEditRot: root._controller !== null &&
                                        root._brdRotEntry !== null &&
                                        root._brdRotEntry.presentOnVehicle &&
                                        !root._controller.writeInProgress
    readonly property bool _rebootRequired: (root._hasTelemetry && root.telemetry.prearmRebootRequired) ||
                                            (root._controller !== null && root._controller.hasRebootRequired)
    readonly property bool _twoColFrame: root.width >= VEGATheme.twoColBreakpoint

    VEGAPageHeader {
        Layout.fillWidth: true
        title: qsTr("Frame & Orientation")
        description: qsTr("Configure Quad frame geometry, board orientation (BRD_ROT), and flash persistence.")
    }

    VEGAPhaseNoticeBanner {
        objectName: "vegaFrame_ramBanner"
        Layout.fillWidth: true
        severity: "info"
        title: (root._controller && !root._controller.calVolatile)
                   ? qsTr("Flash persistence · Boot-only geometry & orientation")
                   : qsTr("RAM-only frame configuration")
        message: (root._controller && !root._controller.calVolatile)
                     ? qsTr("VEGA ARIES accepts Quad (1) with Plus (0) or X (1) and 12 orthogonal BRD_ROT orientations. Changes stage in RAM; Save to Flash and reboot to activate on startup. Selecting a frame configures geometry only and does not enable motor outputs.")
                     : qsTr("VEGA ARIES accepts Quad (1) with Plus (0) or X (1). Settings reset on reboot. Selecting a frame does not create an active motor output path while MOTOR_ENABLE = 0 or PWM_OPERATIONAL = 0.")
    }

    VEGAPhaseNoticeBanner {
        objectName: "vegaFrame_rebootBanner"
        Layout.fillWidth: true
        severity: "warning"
        visible: root._rebootRequired
        title: qsTr("Reboot Required — Arming Blocked (PREARM 0x1000)")
        message: qsTr("FRAME_TYPE, FRAME_CLASS, or BRD_ROT differs from the booted configuration. Save to Flash and power-cycle the vehicle to apply the new geometry or IMU orientation.")
    }

    GridLayout {
        Layout.fillWidth: true
        columns: root._twoColFrame ? 2 : 1
        columnSpacing: VEGATheme.gridGap
        rowSpacing: VEGATheme.sectionSpacing

        VEGACard {
            Layout.fillWidth: true
            Layout.fillHeight: root._twoColFrame
            Layout.alignment: Qt.AlignTop
            title: qsTr("Frame Geometry")
            subtitle: qsTr("Select X (1) or Plus (0) and apply to volatile RAM")

            RowLayout {
                Layout.fillWidth: true
                spacing: VEGATheme.controlGap

                QGCLabel {
                    Layout.preferredWidth: VEGATheme.formLabelWidth * 0.72
                    text: qsTr("Frame type")
                    color: VEGATheme.textSecondary
                    font.pointSize: ScreenTools.defaultFontPointSize
                    wrapMode: Text.WordWrap
                }

                QGCComboBox {
                    objectName: "vegaFrame_typeCombo"
                    Layout.fillWidth: true
                    enabled: root._canEditFrame
                    model: [ qsTr("Quad X (1)"), qsTr("Quad Plus (0)") ]
                    currentIndex: root._draftType === 1 ? 0 : (root._draftType === 0 ? 1 : -1)
                    onActivated: function(index) {
                        if (root._controller && index >= 0) {
                            root._controller.setDraftText("FRAME_TYPE", index === 0 ? "1" : "0")
                        }
                    }
                }
            }

            GridLayout {
                Layout.fillWidth: true
                columns: 2
                columnSpacing: VEGATheme.controlGap
                rowSpacing: VEGATheme.cardBodySpacing

                Button {
                    id: plusButton
                    objectName: "vegaFrame_selectPlus"
                    Layout.fillWidth: true
                    padding: VEGATheme.cardPadding * 0.75
                    hoverEnabled: !ScreenTools.isMobile
                    enabled: root._canEditFrame

                    readonly property bool selected: root._draftType === 0

                    background: Rectangle {
                        color: plusButton.selected ? VEGATheme.selectionSubtle : VEGATheme.bgElevated
                        border.width: 1
                        border.color: plusButton.selected || (plusButton.enabled && plusButton.hovered)
                                          ? VEGATheme.accent
                                          : VEGATheme.borderSubtle
                        radius: ScreenTools.defaultBorderRadius
                    }

                    contentItem: ColumnLayout {
                        spacing: VEGATheme.rowSpacing * 1.8

                        QGCColoredImage {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.preferredWidth: ScreenTools.defaultFontPixelHeight * 4
                            Layout.preferredHeight: Layout.preferredWidth
                            source: "/qmlimages/Airframe/QuadRotorPlus.svg"
                            color: plusButton.selected ? VEGATheme.accent : VEGATheme.textSecondary
                            fillMode: Image.PreserveAspectFit
                        }

                        QGCLabel {
                            Layout.alignment: Qt.AlignHCenter
                            text: qsTr("Quad Plus (0)")
                            color: VEGATheme.textPrimary
                            font.bold: plusButton.selected
                        }

                        QGCLabel {
                            Layout.alignment: Qt.AlignHCenter
                            text: root._confirmedType === 0 ? qsTr("Active in RAM") : qsTr("Select")
                            color: root._confirmedType === 0 ? VEGATheme.accent : VEGATheme.textSecondary
                            font.pointSize: ScreenTools.smallFontPointSize
                        }
                    }

                    onClicked: {
                        if (root._controller) {
                            root._controller.setDraftText("FRAME_TYPE", "0")
                        }
                    }
                }

                Button {
                    id: xButton
                    objectName: "vegaFrame_selectX"
                    Layout.fillWidth: true
                    padding: VEGATheme.cardPadding * 0.75
                    hoverEnabled: !ScreenTools.isMobile
                    enabled: root._canEditFrame

                    readonly property bool selected: root._draftType === 1

                    background: Rectangle {
                        color: xButton.selected ? VEGATheme.selectionSubtle : VEGATheme.bgElevated
                        border.width: 1
                        border.color: xButton.selected || (xButton.enabled && xButton.hovered)
                                          ? VEGATheme.accent
                                          : VEGATheme.borderSubtle
                        radius: ScreenTools.defaultBorderRadius
                    }

                    contentItem: ColumnLayout {
                        spacing: VEGATheme.rowSpacing * 1.8

                        QGCColoredImage {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.preferredWidth: ScreenTools.defaultFontPixelHeight * 4
                            Layout.preferredHeight: Layout.preferredWidth
                            source: "/qmlimages/Airframe/QuadRotorX.svg"
                            color: xButton.selected ? VEGATheme.accent : VEGATheme.textSecondary
                            fillMode: Image.PreserveAspectFit
                        }

                        QGCLabel {
                            Layout.alignment: Qt.AlignHCenter
                            text: qsTr("Quad X (1)")
                            color: VEGATheme.textPrimary
                            font.bold: xButton.selected
                        }

                        QGCLabel {
                            Layout.alignment: Qt.AlignHCenter
                            text: root._confirmedType === 1 ? qsTr("Active in RAM") : qsTr("Select")
                            color: root._confirmedType === 1 ? VEGATheme.accent : VEGATheme.textSecondary
                            font.pointSize: ScreenTools.smallFontPointSize
                        }
                    }

                    onClicked: {
                        if (root._controller) {
                            root._controller.setDraftText("FRAME_TYPE", "1")
                        }
                    }
                }
            }

            QGCLabel {
                objectName: "vegaFrame_statusMessage"
                Layout.fillWidth: true
                visible: root._frameTypeEntry !== null && root._frameTypeEntry.statusMessage !== ""
                text: root._frameTypeEntry ? root._frameTypeEntry.statusMessage : ""
                color: (root._frameTypeEntry &&
                        (root._frameTypeEntry.writeState === VEGAParameterController.WriteState.WriteRejected ||
                         root._frameTypeEntry.writeState === VEGAParameterController.WriteState.WriteTimedOut ||
                         root._frameTypeEntry.writeState === VEGAParameterController.WriteState.ConnectionLost))
                           ? VEGATheme.statusFault
                           : VEGATheme.textPrimary
                font.pointSize: ScreenTools.defaultFontPointSize
                wrapMode: Text.WordWrap
            }

            Flow {
                Layout.fillWidth: true
                spacing: VEGATheme.controlGap

                QGCButton {
                    objectName: "vegaFrame_applyButton"
                    text: qsTr("Apply Frame to RAM")
                    primary: true
                    enabled: root._controller !== null &&
                             root._frameTypeEntry !== null &&
                             root._frameTypeEntry.presentOnVehicle &&
                             root._frameTypeEntry.dirty &&
                             root._frameTypeEntry.draftValid &&
                             !root._controller.writeInProgress
                    onClicked: {
                        if (root._controller) {
                            root._controller.applyParameter("FRAME_TYPE")
                        }
                    }
                }

                QGCButton {
                    objectName: "vegaFrame_revertButton"
                    text: qsTr("Revert")
                    enabled: root._controller !== null &&
                             root._frameTypeEntry !== null &&
                             root._frameTypeEntry.dirty &&
                             !root._controller.writeInProgress
                    onClicked: {
                        if (root._controller) {
                            root._controller.revertDraft("FRAME_TYPE")
                        }
                    }
                }

                QGCButton {
                    objectName: "vegaFrame_retryButton"
                    text: qsTr("Retry")
                    visible: root._frameTypeEntry !== null &&
                             (root._frameTypeEntry.writeState === VEGAParameterController.WriteState.WriteTimedOut ||
                              root._frameTypeEntry.writeState === VEGAParameterController.WriteState.ConnectionLost ||
                              root._frameTypeEntry.writeState === VEGAParameterController.WriteState.WriteRejected)
                    enabled: root._controller !== null &&
                             root._frameTypeEntry !== null &&
                             root._frameTypeEntry.draftValid &&
                             !root._controller.writeInProgress
                    onClicked: {
                        if (root._controller) {
                            root._controller.retryWrite("FRAME_TYPE")
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                height: 1
                color: VEGATheme.borderDivider
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: VEGATheme.controlGap

                QGCLabel {
                    Layout.preferredWidth: VEGATheme.formLabelWidth * 0.72
                    text: qsTr("Board orientation")
                    color: VEGATheme.textSecondary
                    font.pointSize: ScreenTools.defaultFontPointSize
                    wrapMode: Text.WordWrap
                }

                QGCComboBox {
                    objectName: "vegaFrame_brdRotCombo"
                    Layout.fillWidth: true
                    enabled: root._canEditRot
                    model: {
                        if (!root._brdRotEntry || !root._brdRotEntry.hasEnumValues) {
                            return []
                        }
                        var items = []
                        var opts = root._brdRotEntry.enumOptions
                        for (var i = 0; i < opts.length; ++i) {
                            items.push(opts[i].label + " (" + opts[i].value + ")")
                        }
                        return items
                    }
                    currentIndex: {
                        if (!root._brdRotEntry || !root._brdRotEntry.hasEnumValues) {
                            return 0
                        }
                        var opts = root._brdRotEntry.enumOptions
                        for (var i = 0; i < opts.length; ++i) {
                            if (opts[i].value === root._draftRot) {
                                return i
                            }
                        }
                        return 0
                    }
                    onActivated: function(index) {
                        if (root._controller && root._brdRotEntry) {
                            var opts = root._brdRotEntry.enumOptions
                            if (index >= 0 && index < opts.length) {
                                root._controller.setDraftText("BRD_ROT", String(opts[index].value))
                            }
                        }
                    }
                }
            }

            Flow {
                Layout.fillWidth: true
                spacing: VEGATheme.controlGap

                QGCButton {
                    objectName: "vegaFrame_applyBrdRotButton"
                    text: qsTr("Apply Orientation to RAM")
                    enabled: root._controller !== null &&
                             root._brdRotEntry !== null &&
                             root._brdRotEntry.presentOnVehicle &&
                             root._brdRotEntry.dirty &&
                             root._brdRotEntry.draftValid &&
                             !root._controller.writeInProgress
                    onClicked: {
                        if (root._controller) {
                            root._controller.applyParameter("BRD_ROT")
                        }
                    }
                }

                QGCButton {
                    objectName: "vegaFrame_revertBrdRotButton"
                    text: qsTr("Revert Orientation")
                    enabled: root._controller !== null &&
                             root._brdRotEntry !== null &&
                             root._brdRotEntry.dirty &&
                             !root._controller.writeInProgress
                    onClicked: {
                        if (root._controller) {
                            root._controller.revertDraft("BRD_ROT")
                        }
                    }
                }
            }
        }

        VEGACard {
            Layout.fillWidth: true
            Layout.fillHeight: root._twoColFrame
            Layout.alignment: Qt.AlignTop
            title: qsTr("Active Frame")
            subtitle: qsTr("Confirmed firmware values updated only after PARAM_VALUE acknowledgement")
            showStatus: true
            statusObjectName: "vegaFrame_classFixedBadge"
            statusState: root._paramsConfirmed
                            ? VEGACapabilityModel.Available
                            : VEGACapabilityModel.Unknown
            statusLabel: qsTr("Quad (1) fixed")

            RowLayout {
                Layout.fillWidth: true
                spacing: VEGATheme.gridGap

                Rectangle {
                    objectName: "vegaFrame_diagramContainer"
                    Layout.preferredWidth: ScreenTools.defaultFontPixelHeight * 12.5
                    Layout.preferredHeight: ScreenTools.defaultFontPixelHeight * 11.5
                    Layout.alignment: Qt.AlignTop
                    color: VEGATheme.bgInset
                    border.width: 1
                    border.color: VEGATheme.borderSubtle
                    radius: 2

                    Canvas {
                        id: diagramCanvas
                        objectName: "vegaFrame_diagramCanvas"
                        anchors.fill: parent
                        anchors.margins: 4

                        property int frameType: root._confirmedType
                        property color accentCol: VEGATheme.accent
                        property color warnCol: VEGATheme.warningText
                        property color lineCol: VEGATheme.borderSubtle
                        property color textCol: VEGATheme.textPrimary

                        onFrameTypeChanged: requestPaint()
                        onWidthChanged: requestPaint()
                        onHeightChanged: requestPaint()

                        onPaint: {
                            const ctx = getContext("2d")
                            ctx.clearRect(0, 0, width, height)
                            const cx = width * 0.5
                            const cy = height * 0.52
                            const arm = Math.min(width, height) * 0.28

                            // Nose direction arrow
                            ctx.strokeStyle = accentCol
                            ctx.lineWidth = 2
                            ctx.beginPath()
                            ctx.moveTo(cx, cy - arm * 0.35)
                            ctx.lineTo(cx, cy - arm * 1.15)
                            ctx.moveTo(cx - 5, cy - arm * 0.95)
                            ctx.lineTo(cx, cy - arm * 1.15)
                            ctx.lineTo(cx + 5, cy - arm * 0.95)
                            ctx.stroke()

                            ctx.fillStyle = accentCol
                            ctx.font = "bold 9px sans-serif"
                            ctx.textAlign = "center"
                            ctx.fillText("NOSE", cx, 12)

                            // Matches firmware flight/vehicle_control.c mix_quad() and VEGAMotorsPage.qml
                            const motors = (frameType === 0)
                                ? [
                                    {x: cx,       y: cy - arm, label: "M1 CCW", pin: "PWM0 J2-5", cw: false},
                                    {x: cx + arm, y: cy,       label: "M2 CW",  pin: "PWM1 J2-3", cw: true},
                                    {x: cx,       y: cy + arm, label: "M3 CCW", pin: "PWM2 J2-1", cw: false},
                                    {x: cx - arm, y: cy,       label: "M4 CW",  pin: "PWM3 J1-10", cw: true}
                                  ]
                                : [
                                    {x: cx + arm * 0.85, y: cy - arm * 0.85, label: "M1 CW",  pin: "PWM0 J2-5", cw: true},
                                    {x: cx + arm * 0.85, y: cy + arm * 0.85, label: "M2 CCW", pin: "PWM1 J2-3", cw: false},
                                    {x: cx - arm * 0.85, y: cy + arm * 0.85, label: "M3 CW",  pin: "PWM2 J2-1", cw: true},
                                    {x: cx - arm * 0.85, y: cy - arm * 0.85, label: "M4 CCW", pin: "PWM3 J1-10", cw: false}
                                  ]

                            ctx.strokeStyle = lineCol
                            ctx.lineWidth = 2
                            for (let i = 0; i < motors.length; ++i) {
                                ctx.beginPath()
                                ctx.moveTo(cx, cy)
                                ctx.lineTo(motors[i].x, motors[i].y)
                                ctx.stroke()
                            }

                            for (let i = 0; i < motors.length; ++i) {
                                const m = motors[i]
                                ctx.fillStyle = m.cw ? accentCol : warnCol
                                ctx.beginPath()
                                ctx.arc(m.x, m.y, 11, 0, Math.PI * 2)
                                ctx.fill()

                                ctx.fillStyle = "#0B0F14"
                                ctx.font = "bold 8px sans-serif"
                                ctx.textAlign = "center"
                                ctx.fillText(m.cw ? "CW" : "CCW", m.x, m.y + 3)

                                ctx.fillStyle = textCol
                                ctx.font = "bold 8px sans-serif"
                                ctx.fillText(m.label, m.x, m.y - 14)
                                ctx.font = "7px sans-serif"
                                ctx.fillText(m.pin, m.x, m.y + 20)
                            }
                        }
                    }

                    QGCColoredImage {
                        objectName: "vegaFrame_airframeSvg"
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.margins: 4
                        width: ScreenTools.defaultFontPixelHeight * 2.0
                        height: width
                        opacity: 0.75
                        color: VEGATheme.textSecondary
                        fillMode: Image.PreserveAspectFit
                        source: root._confirmedType === 0
                                    ? "/qmlimages/Airframe/QuadRotorPlus.svg"
                                    : "/qmlimages/Airframe/QuadRotorX.svg"
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    spacing: VEGATheme.rowSpacing

                    VEGAKeyValueRow {
                        label: qsTr("FRAME_CLASS (confirmed)")
                        value: root._hasCaps ? root.capabilities.frameClassLabel : qsTr("Unknown")
                        detail: qsTr("Firmware accepts Quad (1) only.")
                        labelColumnWidth: Math.round(ScreenTools.defaultFontPixelWidth * 18)
                        showDivider: true
                    }

                    VEGAKeyValueRow {
                        label: qsTr("FRAME_TYPE (confirmed)")
                        value: root._hasCaps ? root.capabilities.frameTypeLabel : qsTr("Unknown")
                        detail: qsTr("Updates after a PARAM_VALUE acknowledgement.")
                        labelColumnWidth: Math.round(ScreenTools.defaultFontPixelWidth * 18)
                        showDivider: true
                    }

                    VEGAKeyValueRow {
                        label: qsTr("BRD_ROT (confirmed)")
                        valueObjectName: "vegaFrame_brdRotValue"
                        value: root._hasCaps ? root.capabilities.brdRotLabel : qsTr("Unknown")
                        detail: root._rebootRequired
                                    ? qsTr("Orientation/frame change pending reboot")
                                    : qsTr("Active IMU rotation from boot")
                        valueColor: root._rebootRequired ? VEGATheme.warningText : VEGATheme.textPrimary
                        labelColumnWidth: Math.round(ScreenTools.defaultFontPixelWidth * 18)
                        showDivider: true
                    }

                    VEGAKeyValueRow {
                        label: qsTr("Operational mixer / motor path")
                        detail: root._hasCaps ? root.capabilities.frameDetail : ""
                        showStatus: true
                        statusState: root._hasCaps ? root.capabilities.frameOperationalState : VEGACapabilityModel.Unknown
                        labelColumnWidth: Math.round(ScreenTools.defaultFontPixelWidth * 18)
                        showDivider: false
                    }
                }
            }
        }
    }

    VEGACard {
        Layout.fillWidth: true
        title: qsTr("Motor Layout Reference")
        subtitle: qsTr("Informational geometry and live SERVO_OUTPUT_RAW verification")

        GridLayout {
            Layout.fillWidth: true
            columns: root.width >= VEGATheme.subgridBreakpoint ? 2 : 1
            columnSpacing: VEGATheme.gridGap
            rowSpacing: VEGATheme.cardBodySpacing

            VEGAKeyValueRow {
                label: qsTr("Quad X (1)")
                value: qsTr("M1 FR CW (PWM0 J2-5) · M2 RR CCW (PWM1 J2-3) · M3 RL CW (PWM2 J2-1) · M4 FL CCW (PWM3 J1-10)")
                labelColumnWidth: Math.round(ScreenTools.defaultFontPixelWidth * 14)
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("Quad Plus (0)")
                value: qsTr("M1 Front CCW (PWM0 J2-5) · M2 Right CW (PWM1 J2-3) · M3 Rear CCW (PWM2 J2-1) · M4 Left CW (PWM3 J1-10)")
                labelColumnWidth: Math.round(ScreenTools.defaultFontPixelWidth * 14)
                showDivider: true
            }
        }

        VEGAKeyValueRow {
            label: qsTr("Live servo outputs (CH1–CH4)")
            valueObjectName: "vegaFrame_servoOutputsValue"
            value: {
                if (!root._hasTelemetry || !root.telemetry.servoTelemetryValid || root.telemetry.servoOutputs.length < 4) {
                    return qsTr("Unavailable")
                }
                const outs = root.telemetry.servoOutputs
                return qsTr("CH1: %1 · CH2: %2 · CH3: %3 · CH4: %4")
                           .arg(outs[0]).arg(outs[1]).arg(outs[2]).arg(outs[3])
            }
            valueColor: (root._hasTelemetry && root.telemetry.servoTelemetryValid)
                            ? VEGATheme.textPrimary
                            : VEGATheme.muted
            showDivider: true
        }

        VEGAKeyValueRow {
            label: qsTr("Non-Quad frame classes")
            detail: qsTr("Hex, octo, plane and rover classes are rejected by firmware.")
            showStatus: true
            statusState: VEGACapabilityModel.Unsupported
            showDivider: false
        }

        Flow {
            Layout.fillWidth: true
            spacing: VEGATheme.controlGap

            QGCButton {
                objectName: "vegaFrame_disabledMotorTestBtn"
                text: qsTr("Test Motor Spin")
                enabled: false
            }

            QGCButton {
                objectName: "vegaFrame_flashSaveBtn"
                primary: root._controller !== null && root._controller.canSaveToFlash
                text: qsTr("Save to Flash")
                enabled: root._controller !== null && root._controller.canSaveToFlash
                onClicked: {
                    if (root._controller) {
                        root._controller.saveParametersToFlash()
                    }
                }
            }

            QGCLabel {
                text: (root._controller && !root._controller.calVolatile)
                          ? qsTr("Test motors from Motors page. Save changes to U5 flash and reboot to activate FRAME_TYPE/BRD_ROT.")
                          : qsTr("Test motors from the Motors page. Saving to flash is inactive (CAL_VOLATILE = 1).")
                color: root._rebootRequired ? VEGATheme.warningText : VEGATheme.muted
                font.pointSize: ScreenTools.smallFontPointSize
                wrapMode: Text.WordWrap
            }
        }
    }
}
