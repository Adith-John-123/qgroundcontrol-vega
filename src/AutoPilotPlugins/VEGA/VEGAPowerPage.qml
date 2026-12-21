pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls

VEGAPageShell {
    id: root
    objectName: "vegaPower_root"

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
    readonly property var _adcPollEntry: root._controller ? root._controller.entryForName("ADC_POLL_MS") : null
    readonly property var _cellsEntry: root._controller ? root._controller.entryForName("BATT_CELLS") : null
    readonly property int _battCells: (root._cellsEntry && root._cellsEntry.presentOnVehicle &&
                                       root._cellsEntry.confirmedValue > 0)
                                          ? root._cellsEntry.confirmedValue
                                          : 3
    readonly property double _liveVoltageV: {
        if (root._hasTelemetry && root.telemetry.batteryVoltageValid) {
            return root.telemetry.batteryVoltageV
        }
        if (root._hasCaps && root.capabilities.batteryVoltageKnown) {
            return root.capabilities.batteryVoltageV
        }
        return -1.0
    }

    function _powerHealthToCapState(state) {
        switch (state) {
        case 1:
            return VEGACapabilityModel.Available
        case 2:
            return VEGACapabilityModel.NotYetVerified
        case 3:
        case 4:
            return VEGACapabilityModel.NotDetected
        case 0:
        default:
            return VEGACapabilityModel.Unknown
        }
    }

    VEGAPageHeader {
        Layout.fillWidth: true
        title: qsTr("Power & Battery")
        description: qsTr("Live ADC pack voltage, per-cell estimate, multimeter divider calibration, and battery failsafe thresholds.")
    }

    VEGAPhaseNoticeBanner {
        objectName: "vegaPower_unsupportedNote"
        Layout.fillWidth: true
        severity: "warning"
        title: qsTr("Voltage-Only Hardware — Current & SoC Unsupported")
        message: qsTr("VEGA ARIES v3.0 uses an onboard 12-bit ADC divider (batt_mv = adc_raw * BATT_ADC_FS_MV / 4095) with no current shunt/INA219. Current (current_battery = -1) and SoC (battery_remaining = 255) remain explicitly unsupported.")
    }

    VEGACard {
        Layout.fillWidth: true
        title: qsTr("Measured Power Telemetry")
        subtitle: qsTr("SYS_STATUS voltage_battery, BATT_CELLS per-cell calculation, and PWR_RIP")

        VEGAKeyValueRow {
            label: qsTr("Measured Battery Voltage (%1S Pack)").arg(root._battCells)
            detail: root._liveVoltageV > 0
                        ? qsTr("%1 V / cell avg (%2S)")
                              .arg((root._liveVoltageV / root._battCells).toFixed(2))
                              .arg(root._battCells)
                        : (root._hasCaps ? root.capabilities.batteryDetail : qsTr("Awaiting SYS_STATUS battery telemetry"))
            valueObjectName: "vegaPower_voltageValue"
            value: root._liveVoltageV > 0 ? qsTr("%1 V").arg(root._liveVoltageV.toFixed(2)) : qsTr("Unavailable")
            valueColor: {
                if (root._liveVoltageV <= 0) {
                    return VEGATheme.statusNeutral
                }
                if (root._hasTelemetry) {
                    if (root.telemetry.powerHealthState === 3) {
                        return VEGATheme.statusFault
                    }
                    if (root.telemetry.powerHealthState === 2) {
                        return VEGATheme.statusWarning
                    }
                    if (root.telemetry.powerHealthState === 1) {
                        return VEGATheme.statusHealthy
                    }
                }
                return VEGATheme.textPrimary
            }
            showDivider: true
        }

        VEGAKeyValueRow {
            label: qsTr("Power Rail Ripple (PWR_RIP)")
            detail: qsTr("Peak-to-peak ripple reported via NAMED_VALUE_FLOAT PWR_RIP")
            valueObjectName: "vegaPower_rippleValue"
            value: (root._hasTelemetry && root.telemetry.powerRippleValid)
                       ? qsTr("%1 mV").arg(root.telemetry.powerRippleMv.toFixed(1))
                       : qsTr("Unavailable")
            valueColor: (root._hasTelemetry && root.telemetry.powerRippleValid)
                            ? VEGATheme.textPrimary
                            : VEGATheme.muted
            showDivider: true
        }

        VEGAKeyValueRow {
            label: qsTr("Live Threshold Classification")
            detail: root._hasTelemetry
                        ? root.telemetry.powerHealthDetail
                        : qsTr("Awaiting SYS_STATUS power telemetry")
            showStatus: true
            statusObjectName: "vegaPower_thresholdStatusBadge"
            statusState: root._hasTelemetry
                            ? root._powerHealthToCapState(root.telemetry.powerHealthState)
                            : VEGACapabilityModel.Unknown
            statusLabel: root._hasTelemetry ? root.telemetry.powerHealthLabel : ""
            showDivider: true
        }

        VEGAKeyValueRow {
            label: qsTr("ADC Sampling Period (ADC_POLL_MS · Read-Only)")
            value: (root._adcPollEntry && root._adcPollEntry.presentOnVehicle)
                       ? root._adcPollEntry.confirmedDisplayValue
                       : qsTr("Unavailable")
            detail: qsTr("12-bit 3.3 V ADC with configurable BATT_ADC_FS_MV divider scale")
            showDivider: false
        }
    }

    VEGACard {
        Layout.fillWidth: true
        title: qsTr("Multimeter Voltage Divider Trim")
        subtitle: qsTr("Calibrates BATT_ADC_FS_MV using: new_fs = old_fs * measured_V / reported_V")

        RowLayout {
            Layout.fillWidth: true
            spacing: VEGATheme.controlGap

            QGCLabel {
                text: qsTr("Measured pack voltage (V)")
                color: VEGATheme.textSecondary
            }

            QGCTextField {
                id: measuredField
                objectName: "vegaPower_measuredVInput"
                Layout.preferredWidth: ScreenTools.defaultFontPixelWidth * 14
                placeholderText: root._liveVoltageV > 0 ? root._liveVoltageV.toFixed(2) : "12.00"
                enabled: root._calCtrl !== null && root._liveVoltageV > 0 &&
                         root.activeVehicle !== null && !root.activeVehicle.armed
            }

            QGCButton {
                objectName: "vegaPower_btnApplyDivider"
                readonly property double parsedMeasuredV: Number(measuredField.text)
                readonly property int previewFsMv: (root._calCtrl && isFinite(parsedMeasuredV) && parsedMeasuredV > 0.1)
                                                     ? root._calCtrl.previewVoltageDividerFullScaleMv(parsedMeasuredV)
                                                     : -1
                text: previewFsMv > 0
                          ? qsTr("Apply BATT_ADC_FS_MV = %1 mV").arg(previewFsMv)
                          : qsTr("Apply Divider Trim")
                enabled: previewFsMv >= 3300 && root.activeVehicle !== null && !root.activeVehicle.armed
                onClicked: {
                    if (root._calCtrl) {
                        root._calCtrl.applyVoltageDividerTrim(parsedMeasuredV)
                    }
                }
            }
        }

        QGCLabel {
            Layout.fillWidth: true
            text: root._hasTelemetry
                      ? qsTr("Active full-scale: %1 mV · Low/Crit thresholds: %2 V / %3 V")
                            .arg(root.telemetry.powerAdcFullScaleMv)
                            .arg(root.telemetry.powerWarnLowV.toFixed(2))
                            .arg(root.telemetry.powerCritLowV.toFixed(2))
                      : qsTr("Connect with valid battery voltage to calculate divider trim.")
            color: VEGATheme.muted
            font.pointSize: ScreenTools.smallFontPointSize
            wrapMode: Text.WordWrap
        }
    }

    VEGACard {
        objectName: "vegaPower_thresholdsCard"
        Layout.fillWidth: true
        title: qsTr("Pack Configuration, Failsafes & Thresholds")
        subtitle: qsTr("Writable BATT_* parameters in sensor_compat.c; Save to Flash to persist across reboot")

        Repeater {
            model: [
                "BATT_CELLS",
                "BATT_FS_LOW_ACT",
                "BATT_FS_CRT_ACT",
                "BATT_ADC_FS_MV",
                "BATT_PRES_MV",
                "BATT_WARN_LO_MV",
                "BATT_CRIT_LO_MV",
                "BATT_WARN_HI_MV",
                "BATT_CRIT_HI_MV",
                "BATT_MAX_DV_MV",
                "BATT_RIPPLE_MV"
            ]

            VEGAParamRowEditor {
                required property string modelData
                Layout.fillWidth: true
                objectName: "vegaPower_" + modelData
                parameterController: root._controller
                activeVehicle: root.activeVehicle
                paramName: modelData
            }
        }
    }

    VEGACard {
        Layout.fillWidth: true
        title: qsTr("Unsupported Power Telemetry")
        subtitle: qsTr("Current shunt / INA219 and BATTERY_STATUS (147) absent in current hardware")

        VEGAKeyValueRow {
            label: qsTr("Battery Current (A) & Consumed (mAh)")
            detail: qsTr("SYS_STATUS.current_battery = -1 (never coerced to 0)")
            showStatus: true
            statusObjectName: "vegaPower_currentBadge"
            statusState: (root._hasCaps && root.capabilities.batteryCurrentKnown)
                            ? VEGACapabilityModel.Available
                            : VEGACapabilityModel.Unsupported
            showDivider: true
        }

        VEGAKeyValueRow {
            label: qsTr("Remaining Capacity (%) / Power (W)")
            detail: qsTr("SYS_STATUS.battery_remaining = 255; BATTERY_STATUS (147) not emitted")
            showStatus: true
            statusObjectName: "vegaPower_percentBadge"
            statusState: (root._hasCaps && root.capabilities.batteryPercentKnown)
                            ? VEGACapabilityModel.Available
                            : VEGACapabilityModel.Unsupported
            showDivider: false
        }
    }
}
