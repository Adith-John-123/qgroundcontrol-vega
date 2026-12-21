pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls

VEGAPageShell {
    id: root
    objectName: "vegaSensors_root"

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
    readonly property bool _calIdle: root._calCtrl ? root._calCtrl.canStart : false
    readonly property bool _imuCalReady: root._calIdle && root._hasCaps &&
                                         root.capabilities.imuState === VEGACapabilityModel.Available
    readonly property bool _baroCalReady: root._calIdle && root._hasCaps &&
                                          root.capabilities.baroState === VEGACapabilityModel.Available
    readonly property bool _twoColSensors: root.width >= VEGATheme.twoColBreakpoint

    readonly property var _accelOrientations: [
        qsTr("1. Level"),
        qsTr("2. Left"),
        qsTr("3. Right"),
        qsTr("4. Nose Down"),
        qsTr("5. Nose Up"),
        qsTr("6. Inverted")
    ]

    readonly property var _imuBiasAndScaleParams: [
        "GYRO_BIAS_X_MDPS",
        "GYRO_BIAS_Y_MDPS",
        "GYRO_BIAS_Z_MDPS",
        "ACCEL_BIAS_X_MG",
        "ACCEL_BIAS_Y_MG",
        "ACCEL_BIAS_Z_MG",
        "ACC_SCL_X_MP",
        "ACC_SCL_Y_MP",
        "ACC_SCL_Z_MP",
        "TRIM_ROLL_MDEG",
        "TRIM_PITCH_MDEG"
    ]

    readonly property var _baroParams: [
        "BARO_BASE_PA",
        "BARO_P_ALPHA",
        "BARO_T_ALPHA",
        "BARO_P_MEDIAN",
        "BARO_MIN_PA",
        "BARO_MAX_PA",
        "BARO_MAX_STEP_PA",
        "BARO_WARMUP",
        "BARO_BAD_MAX"
    ]

    readonly property var _imuFilterParams: [
        "IMU_ACC_ALPHA",
        "IMU_GYR_ALPHA",
        "IMU_TMP_ALPHA",
        "IMU_ACC_MEDIAN",
        "IMU_GYR_MEDIAN",
        "IMU_ACC_MAX_MG",
        "IMU_GYR_MAX_MDPS",
        "IMU_ACC_MAX_STEP",
        "IMU_GYR_MAX_STEP",
        "IMU_WARMUP",
        "IMU_BAD_MAX"
    ]

    readonly property var _readOnlyMetadataParams: [
        "CAL_SCHEMA",
        "CAL_VOLATILE",
        "MAG_SUPPORTED",
        "IMU_CAL_SAMPLES",
        "BARO_CAL_SAMPLES",
        "BARO_POLL_MS",
        "I2C_BUS",
        "I2C_HZ",
        "GNSS_UART",
        "GNSS_BAUD",
        "GNSS_POLL_BYTES"
    ]

    VEGAPageHeader {
        Layout.fillWidth: true
        title: qsTr("Sensors")
        description: qsTr("Live IMU, barometer, GNSS, and compass status with guided disarmed calibration wizards.")
    }

    VEGAPhaseNoticeBanner {
        objectName: "vegaSensors_calibrationAvailabilityBanner"
        Layout.fillWidth: true
        severity: root._imuCalReady ? "info" : "warning"
        title: root._imuCalReady
                   ? qsTr("Disarmed Calibration Workflow")
                   : qsTr("Calibration Locked — Sensor Unavailable or Disarmed Required")
        message: (root._controller && !root._controller.calVolatile)
                     ? qsTr("Gyroscope (241 p1=1), 6-position Accelerometer (241 p5=1 + 42429), Level Horizon (241 p5=2), and Barometer (241 p3=1) write offsets to RAM. Click Save to Flash on Parameters/Summary to persist to U5 flash. Compass calibration remains unsupported (MAG_SUPPORTED = 0).")
                     : qsTr("Gyroscope, 6-position Accelerometer, Level Horizon, and Barometer calibration run while disarmed and motionless. U5 flash fallback is active, so RAM offsets reset on reboot until flash is available.")
    }

    GridLayout {
        Layout.fillWidth: true
        columns: root._twoColSensors ? 2 : 1
        columnSpacing: VEGATheme.gridGap
        rowSpacing: VEGATheme.sectionSpacing

        VEGACard {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.preferredWidth: root._twoColSensors ? ScreenTools.defaultFontPixelWidth * 28 : -1
            Layout.fillHeight: root._twoColSensors
            Layout.alignment: Qt.AlignTop
            title: qsTr("Calibration Actions")
            subtitle: qsTr("All calibration sequences lock arming and require a healthy sensor")

            QGCButton {
                objectName: "vegaSensors_btnGyroCal"
                Layout.fillWidth: true
                text: qsTr("Gyroscope Calibration")
                enabled: root._imuCalReady
                onClicked: {
                    if (root._calCtrl) {
                        root._calCtrl.startGyroCalibration()
                    }
                }
            }

            QGCButton {
                objectName: "vegaSensors_btnAccelCal"
                Layout.fillWidth: true
                text: qsTr("6-Position Accelerometer")
                enabled: root._imuCalReady
                onClicked: {
                    if (root._calCtrl) {
                        root._calCtrl.startAccelCalibration()
                    }
                }
            }

            QGCButton {
                objectName: "vegaSensors_btnLevelCal"
                Layout.fillWidth: true
                text: qsTr("Level Horizon Trim")
                enabled: root._imuCalReady
                onClicked: {
                    if (root._calCtrl) {
                        root._calCtrl.startLevelHorizon()
                    }
                }
            }

            QGCButton {
                objectName: "vegaSensors_btnCompassCal"
                Layout.fillWidth: true
                text: qsTr("Compass Calibration (MAG_SUPPORTED = 0)")
                enabled: false
            }

            QGCButton {
                objectName: "vegaSensors_btnBaroCal"
                Layout.fillWidth: true
                text: qsTr("Barometer Ground Zero")
                enabled: root._baroCalReady
                onClicked: {
                    if (root._calCtrl) {
                        root._calCtrl.startBaroCalibration()
                    }
                }
            }

            QGCLabel {
                Layout.fillWidth: true
                text: root._hasTelemetry && root.telemetry.imuTelemetryValid
                          ? qsTr("Stillness monitor: |ω| = %1 rad/s (%2)")
                                .arg(root._calCtrl ? root._calCtrl.gyroNormRadS.toFixed(3) : "0.000")
                                .arg((root._calCtrl && root._calCtrl.stillnessOk) ? qsTr("Motionless") : qsTr("Moving"))
                          : qsTr("Awaiting live IMU telemetry for stillness verification.")
                color: (root._calCtrl && root._calCtrl.stillnessOk) ? VEGATheme.textPrimary : VEGATheme.muted
                font.pointSize: ScreenTools.smallFontPointSize
                wrapMode: Text.WordWrap
            }
        }

        VEGACard {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.preferredWidth: root._twoColSensors ? ScreenTools.defaultFontPixelWidth * 44 : -1
            Layout.fillHeight: root._twoColSensors
            Layout.alignment: Qt.AlignTop
            title: qsTr("Live Sensor Tiles (5 Subsystems)")
            subtitle: qsTr("HIGHRES_IMU, SCALED_IMU, GPS_RAW_INT, and board I2C capabilities")

            VEGAKeyValueRow {
                label: qsTr("1. IMU Accelerometer")
                value: (root._hasTelemetry && root.telemetry.imuTelemetryValid)
                           ? qsTr("%1, %2, %3 m/s²")
                                 .arg(root.telemetry.accelMss.x.toFixed(2))
                                 .arg(root.telemetry.accelMss.y.toFixed(2))
                                 .arg(root.telemetry.accelMss.z.toFixed(2))
                           : qsTr("Unavailable")
                detail: root._hasCaps ? root.capabilities.imuDetail : ""
                showStatus: true
                statusState: root._hasCaps ? root.capabilities.imuState : VEGACapabilityModel.Unknown
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("2. IMU Gyroscope")
                value: (root._hasTelemetry && root.telemetry.imuTelemetryValid)
                           ? qsTr("%1, %2, %3 rad/s")
                                 .arg(root.telemetry.gyroRadS.x.toFixed(3))
                                 .arg(root.telemetry.gyroRadS.y.toFixed(3))
                                 .arg(root.telemetry.gyroRadS.z.toFixed(3))
                           : qsTr("Unavailable")
                detail: (root._hasTelemetry && root.telemetry.imuTempValid)
                            ? qsTr("MPU6050 temp %1 °C").arg(root.telemetry.imuTempC.toFixed(1))
                            : ""
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("3. Barometer (DPS368)")
                value: (root._hasTelemetry && root.telemetry.baroTelemetryValid)
                           ? qsTr("%1 hPa · %2 m")
                                 .arg(root.telemetry.absPressureHpa.toFixed(1))
                                 .arg(root.telemetry.pressureAltM.toFixed(2))
                           : qsTr("Unavailable")
                detail: root._hasCaps ? root.capabilities.baroDetail : ""
                showStatus: true
                statusState: root._hasCaps ? root.capabilities.baroState : VEGACapabilityModel.Unknown
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("4. GNSS Receiver")
                value: {
                    if (!root._hasTelemetry || !root.telemetry.gnssTelemetryValid) {
                        return qsTr("Unavailable")
                    }
                    if (root.telemetry.gnssFixValid) {
                        const sats = root.telemetry.gnssSatellites >= 0 ? root.telemetry.gnssSatellites : 0
                        return qsTr("%1 · %2 sats").arg(root.telemetry.gnssFixLabel).arg(sats)
                    }
                    if (root.telemetry.gnssDetected) {
                        return root.telemetry.gnssSatellites >= 0
                                   ? qsTr("%1 (%2 sats)").arg(root.telemetry.gnssFixLabel).arg(root.telemetry.gnssSatellites)
                                   : root.telemetry.gnssFixLabel
                    }
                    return qsTr("No GPS")
                }
                detail: root._hasCaps ? root.capabilities.gnssDetail : ""
                showStatus: true
                statusState: root._hasCaps ? root.capabilities.gnssState : VEGACapabilityModel.Unknown
                showDivider: true
            }

            VEGAKeyValueRow {
                label: qsTr("5. Magnetometer (Disabled)")
                value: qsTr("Not Integrated (MAG_SUPPORTED = 0)")
                valueColor: VEGATheme.muted
                detail: qsTr("External compass hardware uses I2C0 or I2C1 with 4.7 kΩ pull-ups; current firmware keeps 3D_MAG disabled.")
                showStatus: true
                statusObjectName: "vegaSensors_magBadge"
                statusState: root._hasCaps ? root.capabilities.magState : VEGACapabilityModel.Unsupported
                showDivider: false
            }
        }
    }

    VEGACard {
        objectName: "vegaSensors_calWizard"
        Layout.fillWidth: true
        visible: root._calCtrl !== null &&
                 (root._calCtrl.active || root._calCtrl.phaseState !== VEGACalibrationController.Idle)
        title: qsTr("Guided Calibration Progress")
        subtitle: root._calCtrl ? root._calCtrl.statusText : ""

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: Math.round(ScreenTools.defaultFontPixelHeight * 0.55)
            color: VEGATheme.bgInset
            border.width: 1
            border.color: VEGATheme.borderDivider
            radius: 2

            Rectangle {
                height: parent.height
                width: parent.width * (root._calCtrl ? Math.max(0, Math.min(1, root._calCtrl.progressPct / 100.0)) : 0)
                color: (root._calCtrl && root._calCtrl.phaseState === VEGACalibrationController.Failed)
                           ? VEGATheme.badgeFailFg
                           : VEGATheme.accent
            }
        }

        QGCLabel {
            objectName: "vegaSensors_calInstruction"
            Layout.fillWidth: true
            text: root._calCtrl && root._calCtrl.errorText !== ""
                      ? root._calCtrl.errorText
                      : (root._calCtrl ? root._calCtrl.instructionText : "")
            color: (root._calCtrl && root._calCtrl.errorText !== "") ? VEGATheme.badgeFailFg : VEGATheme.textPrimary
            font.bold: true
            wrapMode: Text.WordWrap
        }

        GridLayout {
            Layout.fillWidth: true
            visible: root._calCtrl !== null && root._calCtrl.calType === VEGACalibrationController.CalAccel
            columns: root.width >= VEGATheme.subgridBreakpoint ? 3 : 2
            columnSpacing: VEGATheme.controlGap
            rowSpacing: VEGATheme.rowSpacing

            Repeater {
                model: root._accelOrientations

                Rectangle {
                    id: accelStepTile
                    required property string modelData
                    required property int index
                    readonly property bool isDone: root._calCtrl &&
                                                   accelStepTile.index < root._calCtrl.accelStepsDone.length &&
                                                   root._calCtrl.accelStepsDone[accelStepTile.index] === true
                    readonly property bool isCurrent: root._calCtrl && root._calCtrl.active &&
                                                      root._calCtrl.accelStep === accelStepTile.index &&
                                                      !accelStepTile.isDone
                    Layout.fillWidth: true
                    implicitHeight: ScreenTools.defaultFontPixelHeight * 2.2
                    radius: ScreenTools.defaultBorderRadius
                    color: accelStepTile.isCurrent ? VEGATheme.bgCardHeader : VEGATheme.bgInset
                    border.width: accelStepTile.isCurrent ? 2 : 1
                    border.color: accelStepTile.isDone
                                      ? VEGATheme.badgePassFg
                                      : (accelStepTile.isCurrent ? VEGATheme.accent : VEGATheme.borderDivider)

                    QGCLabel {
                        anchors.centerIn: parent
                        text: accelStepTile.isDone
                                  ? qsTr("%1 (Done)").arg(accelStepTile.modelData)
                                  : accelStepTile.modelData
                        color: accelStepTile.isDone ? VEGATheme.badgePassFg : VEGATheme.textPrimary
                        font.pointSize: ScreenTools.smallFontPointSize
                        font.bold: accelStepTile.isCurrent
                    }
                }
            }
        }

        Flow {
            Layout.fillWidth: true
            spacing: VEGATheme.controlGap

            QGCButton {
                objectName: "vegaSensors_btnNextAccelPos"
                visible: root._calCtrl !== null && root._calCtrl.active &&
                         root._calCtrl.calType === VEGACalibrationController.CalAccel
                enabled: visible && root._calCtrl.phaseState === VEGACalibrationController.WaitingForStep &&
                         root._calCtrl.accelStep < 6
                text: qsTr("Capture Position (%1/6)").arg(root._calCtrl ? root._calCtrl.accelStep + 1 : 1)
                onClicked: {
                    if (root._calCtrl) {
                        root._calCtrl.confirmAccelPosition()
                    }
                }
            }

            QGCButton {
                objectName: "vegaSensors_btnCancelCal"
                visible: root._calCtrl !== null && root._calCtrl.active
                text: qsTr("Cancel Calibration (#80)")
                onClicked: {
                    if (root._calCtrl) {
                        root._calCtrl.cancelCalibration()
                    }
                }
            }

            QGCButton {
                objectName: "vegaSensors_btnSaveFlash"
                visible: root._calCtrl !== null && !root._calCtrl.active &&
                         root._calCtrl.phaseState === VEGACalibrationController.Completed &&
                         root._controller !== null && root._controller.flashDirtyCount > 0
                enabled: root._controller !== null && root._controller.canSaveToFlash
                text: qsTr("Save Calibrated Params to Flash")
                onClicked: {
                    if (root._controller) {
                        root._controller.saveParametersToFlash()
                    }
                }
            }
        }
    }

    VEGACard {
        Layout.fillWidth: true
        title: qsTr("IMU Biases, Scales, and Horizon Trim")
        subtitle: qsTr("Updated automatically by gyroscope, 6-position accelerometer, and level horizon calibrations")

        Repeater {
            model: root._imuBiasAndScaleParams

            VEGAParamRowEditor {
                required property string modelData
                objectName: "vegaSensors_param_" + modelData
                Layout.fillWidth: true
                parameterController: root._controller
                activeVehicle: root.activeVehicle
                paramName: modelData
            }
        }
    }

    VEGACard {
        Layout.fillWidth: true
        title: qsTr("Barometer Reference and Filters")
        subtitle: qsTr("BARO_BASE_PA reference and DPS368 filter/health bounds")

        Repeater {
            model: root._baroParams

            VEGAParamRowEditor {
                required property string modelData
                objectName: "vegaSensors_param_" + modelData
                Layout.fillWidth: true
                parameterController: root._controller
                activeVehicle: root.activeVehicle
                paramName: modelData
            }
        }
    }

    VEGACard {
        Layout.fillWidth: true
        title: qsTr("IMU Filters and Health Thresholds")
        subtitle: qsTr("Low-pass alphas, median filters, plausibility limits, warmup and fault tolerance")

        Repeater {
            model: root._imuFilterParams

            VEGAParamRowEditor {
                required property string modelData
                objectName: "vegaSensors_param_" + modelData
                Layout.fillWidth: true
                parameterController: root._controller
                activeVehicle: root.activeVehicle
                paramName: modelData
            }
        }
    }

    VEGACard {
        Layout.fillWidth: true
        title: qsTr("Calibration and Bus Metadata")
        subtitle: qsTr("Compile-time firmware constants confirmed via MAVLink PARAM_VALUE")

        Repeater {
            model: root._readOnlyMetadataParams

            VEGAKeyValueRow {
                required property string modelData
                required property int index
                property var _entry: root._controller ? root._controller.entryForName(modelData) : null
                label: modelData
                value: (_entry && _entry.presentOnVehicle) ? _entry.confirmedDisplayValue : qsTr("Unavailable")
                detail: _entry ? _entry.shortDescription : ""
                showDivider: index < root._readOnlyMetadataParams.length - 1
            }
        }
    }
}
