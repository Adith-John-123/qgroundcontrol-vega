pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls

VEGAPageShell {
    id: root
    objectName: "vegaTuning_root"

    property var activeVehicle: null
    property var capabilities: null
    property var telemetry: null
    property var parameterController: null
    property var tuningController: null

    property int _subTabIndex: 0

    readonly property var _controller: root.parameterController
                                         ? root.parameterController
                                         : (root.activeVehicle && root.activeVehicle.autopilotPlugin
                                                ? root.activeVehicle.autopilotPlugin.parameterController
                                                : null)
    readonly property var _tuningCtrl: root.tuningController
                                         ? root.tuningController
                                         : (root.activeVehicle && root.activeVehicle.autopilotPlugin
                                                ? root.activeVehicle.autopilotPlugin.tuningController
                                                : null)
    readonly property bool _pidSupported: root._tuningCtrl !== null && root._tuningCtrl.pidSupported
    readonly property bool _hasCaps: root.capabilities !== null

    readonly property var _rateParams: [
        "PID_ROLL_KP_MP",  "PID_ROLL_KI_MP",  "PID_ROLL_KD_MP",  "RAT_RLL_IMAX",
        "PID_PITCH_KP_MP", "PID_PITCH_KI_MP", "PID_PITCH_KD_MP", "RAT_PIT_IMAX",
        "PID_YAW_KP_MP",   "PID_YAW_KI_MP",   "PID_YAW_KD_MP",   "RAT_YAW_IMAX"
    ]
    readonly property var _angleParams: [
        "ANG_RLL_P_MP", "ANG_PIT_P_MP", "ANG_YAW_P_MP"
    ]
    readonly property var _filterParams: [
        "IMU_LPF_HZ", "DTERM_LPF_HZ"
    ]
    readonly property var _activeParamList: root._subTabIndex === 0
                                              ? root._rateParams
                                              : (root._subTabIndex === 1 ? root._angleParams : root._filterParams)

    Component.onCompleted: {
        if (root._tuningCtrl) {
            root._tuningCtrl.onPageActivated()
        }
    }

    Component.onDestruction: {
        if (root._tuningCtrl) {
            root._tuningCtrl.onPageDeactivated()
        }
    }

    VEGAPageHeader {
        Layout.fillWidth: true
        title: qsTr("PID & Filter Tuning")
        description: qsTr("Rate PID, angle outer loop, and LPF tuning with release/Enter/Apply-only PARAM_SET and step-response telemetry.")
    }

    VEGAPhaseNoticeBanner {
        objectName: "vegaTuning_statusBanner"
        Layout.fillWidth: true
        severity: root._pidSupported ? "healthy" : "warning"
        title: root._pidSupported
                   ? qsTr("Closed-loop PID Tuning Active (PID_SUPPORTED = 1)")
                   : qsTr("PID Tuning Unavailable (PID_SUPPORTED = 0)")
        message: root._pidSupported
                     ? qsTr("Dragging sliders previews values locally without spamming the MAVLink link; PARAM_SET is transmitted only when releasing the slider, pressing Enter, or clicking Apply. Use Save to Flash on Summary/Parameters to persist to U5.")
                     : qsTr("The connected firmware reports PID_SUPPORTED = 0. Tuning controls remain locked.")
    }

    // Sub-tab bar + Undo action
    VEGACard {
        Layout.fillWidth: true
        title: qsTr("Tuning Groups")
        showStatus: true
        statusState: root._hasCaps ? root.capabilities.tuningState : VEGACapabilityModel.Unknown

        RowLayout {
            Layout.fillWidth: true
            spacing: VEGATheme.controlGap

            QGCButton {
                objectName: "vegaTuning_tabRate"
                text: qsTr("Rate PID")
                primary: root._subTabIndex === 0
                onClicked: root._subTabIndex = 0
            }

            QGCButton {
                objectName: "vegaTuning_tabAngle"
                text: qsTr("Angle Outer Loop")
                primary: root._subTabIndex === 1
                onClicked: root._subTabIndex = 1
            }

            QGCButton {
                objectName: "vegaTuning_tabFilter"
                text: qsTr("Filters")
                primary: root._subTabIndex === 2
                onClicked: root._subTabIndex = 2
            }

            Item { Layout.fillWidth: true }

            QGCButton {
                objectName: "vegaTuning_undoBtn"
                text: qsTr("Undo Last Tune")
                enabled: root._pidSupported && root._tuningCtrl !== null && root._tuningCtrl.canUndo
                onClicked: {
                    if (root._tuningCtrl) {
                        root._tuningCtrl.undoLastTune()
                    }
                }
            }
        }

        QGCLabel {
            objectName: "vegaTuning_undoStatus"
            Layout.fillWidth: true
            text: root._tuningCtrl
                      ? (root._tuningCtrl.statusMessage !== ""
                             ? root._tuningCtrl.statusMessage
                             : qsTr("Last undoable change: %1").arg(root._tuningCtrl.lastUndoDescription))
                      : ""
            color: VEGATheme.textSecondary
            font.pointSize: ScreenTools.smallFontPointSize
            wrapMode: Text.WordWrap
        }
    }

    // Parameter Slider + SpinBox Grid (never writes during drag!)
    VEGACard {
        objectName: "vegaTuning_editorCard"
        Layout.fillWidth: true
        title: root._subTabIndex === 0
                   ? qsTr("Rate PID Gains & IMAX (milli-units)")
                   : (root._subTabIndex === 1 ? qsTr("Attitude Angle P Gains (milli-units)") : qsTr("IMU & D-Term Low-Pass Filters (Hz)"))
        subtitle: qsTr("Slider release, Enter key, or Apply commits PARAM_SET to RAM")

        Repeater {
            model: root._activeParamList

            Rectangle {
                id: paramRow
                required property string modelData
                readonly property var entry: root._controller ? root._controller.entryForName(modelData) : null
                readonly property bool editable: root._pidSupported && entry !== null &&
                                                 entry.presentOnVehicle && !entry.readOnly
                readonly property int confirmedVal: entry ? entry.confirmedValue : 0
                property int pendingVal: confirmedVal

                onConfirmedValChanged: {
                    if (!gainSlider.pressed && !spinBox.activeFocus) {
                        pendingVal = confirmedVal
                    }
                }

                Layout.fillWidth: true
                implicitHeight: rowCol.implicitHeight + VEGATheme.cardPadding * 0.65
                color: VEGATheme.bgInset
                border.width: 1
                border.color: paramRow.pendingVal !== paramRow.confirmedVal ? VEGATheme.accent : VEGATheme.borderDivider
                radius: ScreenTools.defaultBorderRadius

                ColumnLayout {
                    id: rowCol
                    anchors.fill: parent
                    anchors.margins: VEGATheme.cardPadding * 0.45
                    spacing: VEGATheme.rowSpacing

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: VEGATheme.controlGap

                        ColumnLayout {
                            Layout.preferredWidth: VEGATheme.formLabelWidth * 1.15
                            spacing: 1

                            QGCLabel {
                                text: paramRow.modelData
                                font.bold: true
                                color: VEGATheme.textPrimary
                            }

                            QGCLabel {
                                text: paramRow.entry ? paramRow.entry.shortDescription : ""
                                color: VEGATheme.textSecondary
                                font.pointSize: ScreenTools.smallFontPointSize
                                wrapMode: Text.WordWrap
                            }
                        }

                        QGCSlider {
                            id: gainSlider
                            objectName: "vegaTuning_slider_" + paramRow.modelData
                            Layout.fillWidth: true
                            enabled: paramRow.editable
                            from: paramRow.entry ? paramRow.entry.minValue : 0
                            to: paramRow.entry ? paramRow.entry.maxValue : 100
                            stepSize: 1
                            value: paramRow.pendingVal

                            onMoved: {
                                paramRow.pendingVal = Math.round(value)
                            }
                            onPressedChanged: {
                                if (!pressed && paramRow.editable && root._tuningCtrl) {
                                    paramRow.pendingVal = Math.round(value)
                                    root._tuningCtrl.commitParameter(paramRow.modelData, paramRow.pendingVal)
                                }
                            }
                        }

                        SpinBox {
                            id: spinBox
                            objectName: "vegaTuning_spin_" + paramRow.modelData
                            Layout.preferredWidth: ScreenTools.defaultFontPixelWidth * 15
                            enabled: paramRow.editable
                            editable: true
                            from: paramRow.entry ? paramRow.entry.minValue : 0
                            to: paramRow.entry ? paramRow.entry.maxValue : 100
                            value: paramRow.pendingVal

                            onValueModified: {
                                paramRow.pendingVal = value
                            }
                            Keys.onReturnPressed: {
                                if (paramRow.editable && root._tuningCtrl) {
                                    paramRow.pendingVal = value
                                    root._tuningCtrl.commitParameter(paramRow.modelData, value)
                                }
                            }
                            Keys.onEnterPressed: {
                                if (paramRow.editable && root._tuningCtrl) {
                                    paramRow.pendingVal = value
                                    root._tuningCtrl.commitParameter(paramRow.modelData, value)
                                }
                            }
                        }

                        QGCButton {
                            objectName: "vegaTuning_apply_" + paramRow.modelData
                            text: qsTr("Apply")
                            enabled: paramRow.editable && (paramRow.pendingVal !== paramRow.confirmedVal)
                            onClicked: {
                                if (root._tuningCtrl) {
                                    root._tuningCtrl.commitParameter(paramRow.modelData, paramRow.pendingVal)
                                }
                            }
                        }
                    }

                    QGCLabel {
                        Layout.fillWidth: true
                        text: paramRow.entry
                                  ? qsTr("Confirmed: %1%2 · Range [%3..%4]")
                                        .arg(paramRow.confirmedVal)
                                        .arg(paramRow.entry.units !== "" ? (" " + paramRow.entry.units) : "")
                                        .arg(paramRow.entry.minValue)
                                        .arg(paramRow.entry.maxValue)
                                  : ""
                        color: VEGATheme.muted
                        font.pointSize: ScreenTools.smallFontPointSize
                    }
                }
            }
        }
    }

    // 200-point Live Step-Response Plot (ATTITUDE_TARGET #83 vs ATTITUDE rates)
    VEGACard {
        objectName: "vegaTuning_plotCard"
        Layout.fillWidth: true
        title: qsTr("Live Step Response (200-pt Setpoint vs Measured Rate)")
        subtitle: root._tuningCtrl ? root._tuningCtrl.streamStatusLabel : qsTr("Tuning telemetry unavailable")

        RowLayout {
            Layout.fillWidth: true
            spacing: VEGATheme.controlGap

            QGCButton {
                objectName: "vegaTuning_axisRoll"
                text: qsTr("Roll")
                primary: root._tuningCtrl !== null && root._tuningCtrl.activeAxis === 0
                onClicked: {
                    if (root._tuningCtrl) {
                        root._tuningCtrl.setActiveAxis(0)
                    }
                }
            }

            QGCButton {
                objectName: "vegaTuning_axisPitch"
                text: qsTr("Pitch")
                primary: root._tuningCtrl !== null && root._tuningCtrl.activeAxis === 1
                onClicked: {
                    if (root._tuningCtrl) {
                        root._tuningCtrl.setActiveAxis(1)
                    }
                }
            }

            QGCButton {
                objectName: "vegaTuning_axisYaw"
                text: qsTr("Yaw")
                primary: root._tuningCtrl !== null && root._tuningCtrl.activeAxis === 2
                onClicked: {
                    if (root._tuningCtrl) {
                        root._tuningCtrl.setActiveAxis(2)
                    }
                }
            }

            Item { Layout.fillWidth: true }

            QGCLabel {
                text: root._tuningCtrl
                          ? qsTr("%1 / %2 samples · Cyan=Setpoint · Amber=Measured (deg/s)")
                                .arg(root._tuningCtrl.sampleCount)
                                .arg(200)
                          : ""
                color: VEGATheme.textSecondary
                font.pointSize: ScreenTools.smallFontPointSize
            }

            QGCButton {
                text: qsTr("Clear")
                enabled: root._tuningCtrl !== null && root._tuningCtrl.sampleCount > 0
                onClicked: {
                    if (root._tuningCtrl) {
                        root._tuningCtrl.clearPlot()
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: ScreenTools.defaultFontPixelHeight * 14
            color: VEGATheme.bgInset
            border.width: 1
            border.color: VEGATheme.borderDivider
            radius: ScreenTools.defaultBorderRadius

            Canvas {
                id: stepCanvas
                objectName: "vegaTuning_stepCanvas"
                anchors.fill: parent
                anchors.margins: 8

                readonly property var points: root._tuningCtrl ? root._tuningCtrl.plotPoints : []
                onPointsChanged: requestPaint()

                onPaint: {
                    const ctx = getContext("2d")
                    ctx.reset()
                    ctx.clearRect(0, 0, width, height)

                    // Grid lines
                    ctx.strokeStyle = VEGATheme.borderDivider
                    ctx.lineWidth = 1
                    for (let g = 0; g <= 4; ++g) {
                        const gy = (height * g) / 4
                        ctx.beginPath()
                        ctx.moveTo(0, gy)
                        ctx.lineTo(width, gy)
                        ctx.stroke()
                    }

                    const pts = points
                    if (!pts || pts.length < 2) {
                        return
                    }

                    let maxAbs = 30.0
                    for (let i = 0; i < pts.length; ++i) {
                        maxAbs = Math.max(maxAbs, Math.abs(pts[i].meas))
                        if (pts[i].hasSetpoint) {
                            maxAbs = Math.max(maxAbs, Math.abs(pts[i].sp))
                        }
                    }

                    const toY = function(val) {
                        const norm = (maxAbs - val) / (2 * maxAbs)
                        return Math.max(2, Math.min(height - 2, norm * height))
                    }
                    const stepX = width / Math.max(1, pts.length - 1)

                    // Measured rate curve (amber)
                    ctx.strokeStyle = VEGATheme.warningIndicator
                    ctx.lineWidth = 2
                    ctx.beginPath()
                    for (let i = 0; i < pts.length; ++i) {
                        const px = i * stepX
                        const py = toY(pts[i].meas)
                        if (i === 0) {
                            ctx.moveTo(px, py)
                        } else {
                            ctx.lineTo(px, py)
                        }
                    }
                    ctx.stroke()

                    // Setpoint curve (accent cyan/blue) when supported
                    ctx.strokeStyle = VEGATheme.accent
                    ctx.lineWidth = 2
                    ctx.beginPath()
                    let startedSp = false
                    for (let i = 0; i < pts.length; ++i) {
                        if (!pts[i].hasSetpoint) {
                            startedSp = false
                            continue
                        }
                        const px = i * stepX
                        const py = toY(pts[i].sp)
                        if (!startedSp) {
                            ctx.moveTo(px, py)
                            startedSp = true
                        } else {
                            ctx.lineTo(px, py)
                        }
                    }
                    ctx.stroke()
                }
            }

            QGCLabel {
                anchors.centerIn: parent
                visible: !root._tuningCtrl || root._tuningCtrl.sampleCount < 2
                text: (root._tuningCtrl && !root._tuningCtrl.streamSupported)
                          ? qsTr("Setpoint stream unsupported; awaiting ATTITUDE samples")
                          : qsTr("Awaiting live ATTITUDE / ATTITUDE_TARGET samples...")
                color: VEGATheme.muted
                font.pointSize: ScreenTools.smallFontPointSize
            }
        }
    }
}
