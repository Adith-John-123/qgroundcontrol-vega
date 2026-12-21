pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls

VEGAPageShell {
    id: root
    objectName: "vegaFlightOps_root"

    property var activeVehicle: null
    property var capabilities: null
    property var telemetry: null
    property var parameterController: null

    property bool _chkAreaClear: false
    property bool _chkAirframeSecured: false
    property bool _chkKillSwitchReady: false

    readonly property bool _hasCaps: capabilities !== null
    readonly property bool _hasTelemetry: telemetry !== null
    readonly property bool _linkLive: _hasTelemetry && telemetry.linkActive && !telemetry.telemetryStale
    readonly property bool _hbLive: _linkLive && telemetry.heartbeatFresh
    readonly property var _controller: root.parameterController
                                         ? root.parameterController
                                         : (root.activeVehicle && root.activeVehicle.autopilotPlugin
                                                ? root.activeVehicle.autopilotPlugin.parameterController
                                                : null)
    readonly property var _unlockEntry: root._controller ? root._controller.entryForName("FLIGHT_UNLOCK") : null
    readonly property var _motorEnableEntry: root._controller ? root._controller.entryForName("MOTOR_ENABLE") : null
    readonly property bool _flightUnlocked: root._unlockEntry !== null && root._unlockEntry.presentOnVehicle &&
                                            root._unlockEntry.confirmedValue !== 0
    readonly property bool _motorEnabled: root._motorEnableEntry !== null && root._motorEnableEntry.presentOnVehicle &&
                                          root._motorEnableEntry.confirmedValue !== 0
    readonly property bool _prearmClear: root._hasTelemetry && root._linkLive && root.telemetry.prearmMaskValid &&
                                         root.telemetry.prearmMask === 0
    readonly property bool _homeValid: Boolean(root.activeVehicle && root.activeVehicle.homePosition &&
                                               root.activeVehicle.homePosition.isValid)
    readonly property bool _gnss3dValid: Boolean(root._linkLive && root.telemetry.gnssFixValid &&
                                                 root.telemetry.gnssFixType >= 3 &&
                                                 isFinite(root.telemetry.gnssLat) && isFinite(root.telemetry.gnssLon))
    readonly property bool _baroReady: Boolean(root._linkLive && root.telemetry.baroHealthy &&
                                               root.telemetry.baroTelemetryValid && root.telemetry.relativeAltValid)
    readonly property bool _canNormalArm: root._hbLive && root.telemetry && !root.telemetry.armed &&
                                          root._prearmClear && root._flightUnlocked && root._motorEnabled
    readonly property bool _canForceArm: false
    readonly property bool _canDisarm: root._linkLive && root.telemetry.armed
    readonly property bool _canTakeoff: root._hbLive && root.telemetry.armed && root.telemetry.attitudeValid &&
                                        root._baroReady
    readonly property bool _canLoiter: false
    readonly property bool _canLand: root._hbLive && root.telemetry.armed && root.telemetry.attitudeValid &&
                                     root._baroReady
    readonly property bool _canRtl: root._hbLive && root.telemetry.armed && root.telemetry.attitudeValid &&
                                    root._baroReady && root._gnss3dValid && root._homeValid
    readonly property bool _canAbort: root._hasTelemetry && root.telemetry.linkActive && root._hasCaps &&
                                      root.capabilities.flightTerminationSupported
    readonly property bool _canSetHome: root._hbLive && !root.telemetry.armed && root.telemetry.gnssFixValid &&
                                        isFinite(root.telemetry.gnssLat) && isFinite(root.telemetry.gnssLon)

    function _collectBaseFlightMissing(requireArmed, includeAttitude, includeBaro) {
        const missing = []
        if (!root._hasTelemetry || !root.telemetry.linkActive) {
            missing.push(qsTr("link disconnected"))
            return missing
        }
        if (root.telemetry.telemetryStale) {
            missing.push(qsTr("telemetry stale"))
        }
        if (!root.telemetry.heartbeatFresh) {
            missing.push(qsTr("HEARTBEAT stale"))
        }
        if (requireArmed && !root.telemetry.armed) {
            missing.push(qsTr("vehicle disarmed"))
        }
        if (includeAttitude && !root.telemetry.attitudeValid) {
            missing.push(qsTr("attitude invalid"))
        }
        if (includeBaro) {
            if (!root.telemetry.baroHealthy) {
                missing.push(qsTr("barometer unhealthy"))
            } else if (!root.telemetry.baroTelemetryValid) {
                missing.push(qsTr("barometer telemetry unavailable"))
            }
            if (!root.telemetry.relativeAltValid) {
                missing.push(qsTr("relative altitude invalid"))
            }
        }
        return missing
    }

    function _normalArmStatusText() {
        const missing = root._collectBaseFlightMissing(false, false, false)
        if (root._hasTelemetry && root.telemetry.armed) {
            missing.push(qsTr("already armed"))
        }
        if (root._hasTelemetry && !root._prearmClear) {
            missing.push(root.telemetry.prearmMaskValid ? qsTr("PREARM_MSK nonzero") : qsTr("PREARM_MSK unavailable"))
        }
        if (!root._flightUnlocked) {
            missing.push(qsTr("FLIGHT_UNLOCK=0"))
        }
        if (!root._motorEnabled) {
            missing.push(qsTr("MOTOR_ENABLE=0"))
        }
        return missing.length === 0 ? qsTr("Ready (firmware-gated)") : qsTr("[Telemetry/Policy] Blocked: %1").arg(missing.join(", "))
    }

    function _takeoffStatusText() {
        const missing = root._collectBaseFlightMissing(true, true, true)
        return missing.length === 0 ? qsTr("Ready (QGC preconditions met; FW still validates)") : qsTr("[Telemetry] Blocked: %1").arg(missing.join(", "))
    }

    function _landStatusText() {
        const missing = root._collectBaseFlightMissing(true, true, true)
        return missing.length === 0 ? qsTr("Ready (QGC preconditions met; FW still validates)") : qsTr("[Telemetry] Blocked: %1").arg(missing.join(", "))
    }

    function _rtlStatusText() {
        const missing = root._collectBaseFlightMissing(true, true, true)
        if (root._hasTelemetry && root.telemetry.linkActive) {
            if (!root.telemetry.gnssFixValid || root.telemetry.gnssFixType < 3 ||
                    !isFinite(root.telemetry.gnssLat) || !isFinite(root.telemetry.gnssLon)) {
                missing.push(qsTr("GNSS 3D fix unavailable"))
            }
            if (!root._homeValid) {
                missing.push(qsTr("home position invalid"))
            }
        }
        return missing.length === 0 ? qsTr("Ready (QGC preconditions met; FW still validates)") : qsTr("[Telemetry] Blocked: %1").arg(missing.join(", "))
    }

    function _abortStatusText() {
        if (!root._hasTelemetry || !root.telemetry.linkActive) {
            return qsTr("[Telemetry] Blocked: link disconnected")
        }
        if (!root._hasCaps || !root.capabilities.flightTerminationSupported) {
            return qsTr("[Firmware] Blocked: FLIGHT_TERMINATION (2048) not advertised")
        }
        return root.telemetry.heartbeatFresh
                   ? qsTr("Available (requires confirmation; cuts motors to idle)")
                   : qsTr("Available despite stale HEARTBEAT (link active; cuts motors to idle)")
    }

    function _setHomeStatusText() {
        const missing = root._collectBaseFlightMissing(false, false, false)
        if (root._hasTelemetry && root.telemetry.armed) {
            missing.push(qsTr("must be disarmed"))
        }
        if (root._hasTelemetry && (!root.telemetry.gnssFixValid ||
                                   !isFinite(root.telemetry.gnssLat) || !isFinite(root.telemetry.gnssLon))) {
            missing.push(qsTr("GNSS fix invalid"))
        }
        return missing.length === 0 ? qsTr("Ready (GNSS fix valid while disarmed)") : qsTr("[Telemetry] Blocked: %1").arg(missing.join(", "))
    }
    readonly property string _unavailableReason: {
        if (!root._hasTelemetry || !root.telemetry.linkActive) {
            return qsTr("Disconnected")
        }
        if (root.telemetry.telemetryStale) {
            return qsTr("Telemetry stale")
        }
        return qsTr("Unavailable")
    }

    function _statusSeverityColor(sevLabel) {
        if (sevLabel === "ERROR" || sevLabel === "CRITICAL" || sevLabel === "EMERGENCY") {
            return VEGATheme.errorText
        }
        if (sevLabel === "WARNING" || sevLabel === "NOTICE") {
            return VEGATheme.warningText
        }
        return VEGATheme.textSecondary
    }

    VEGAPageHeader {
        Layout.fillWidth: true
        title: qsTr("Flight Operations & Telemetry Dashboard")
        description: qsTr("Preflight verification, MAVLink arming/termination, flight commands, mission RAM sync, and STATUSTEXT feed.")
    }

    VEGAPhaseNoticeBanner {
        objectName: "vegaFlightOps_safetyBanner"
        Layout.fillWidth: true
        severity: root._canNormalArm ? "healthy" : "warning"
        title: root._canNormalArm
                   ? qsTr("Pre-arm checks passing — Flight Ops unlocked")
                   : qsTr("Flight Arming Safety Interlocks Active")
        message: root._canNormalArm
                     ? qsTr("FLIGHT_UNLOCK=1, MOTOR_ENABLE=1, and PREARM_MSK=0x0000. Standard Arm, Takeoff, Land, RTL, and Abort (185) obey QGC preconditions (which do not replace firmware validation). Force Arm (21196) and Loiter position hold are disabled in this UI.")
                     : qsTr("Normal Arm (400) stays disabled until PREARM_MSK == 0x0000, FLIGHT_UNLOCK = 1, and MOTOR_ENABLE = 1. Force Arm (21196) is disabled because firmware bypasses both FLIGHT_UNLOCK and PREARM_MSK. Loiter position hold is disabled because firmware lacks a position-hold controller.")
    }

    // 1. Live Flight Telemetry Dashboard
    VEGACard {
        objectName: "vegaFlightOps_dashboardCard"
        Layout.fillWidth: true
        title: qsTr("Live Telemetry Dashboard")
        subtitle: qsTr("Direct HEARTBEAT, SYS_STATUS, ATTITUDE, HIGHRES_IMU, GPS_RAW_INT, and GLOBAL_POSITION_INT feeds")

        VEGAKeyValueRow {
            objectName: "vegaFlightOps_modeArmedRow"
            label: qsTr("Flight Mode & Arm State")
            value: {
                if (!root._hasTelemetry || !root.telemetry.linkActive) {
                    return qsTr("Disconnected")
                }
                if (root.telemetry.telemetryStale || !root.telemetry.heartbeatFresh) {
                    return qsTr("Unavailable (HEARTBEAT stale)")
                }
                const mode = root.telemetry.flightModeLabel !== "" ? root.telemetry.flightModeLabel : qsTr("Unknown")
                const armText = root.telemetry.armed ? qsTr("Armed") : qsTr("Disarmed")
                return qsTr("%1 · %2").arg(mode).arg(armText)
            }
            valueColor: !root._hbLive
                            ? VEGATheme.statusNeutral
                            : (root.telemetry.armed ? VEGATheme.statusWarning : VEGATheme.textPrimary)
            detail: root._hbLive
                        ? qsTr("HEARTBEAT #0 · base_mode=%1 · custom_mode=%2 · HB age %3 ms")
                              .arg(root.telemetry.baseMode)
                              .arg(root.telemetry.customMode)
                              .arg(Math.max(0, root.telemetry.lastHeartbeatAgeMs))
                        : qsTr("Requires fresh HEARTBEAT #0 from vehicle (no fabricated default shown).")
            showDivider: true
        }

        VEGAKeyValueRow {
            objectName: "vegaFlightOps_attitudeRow"
            label: qsTr("Attitude (Roll / Pitch / Yaw)")
            value: (root._linkLive && root.telemetry.attitudeValid &&
                    isFinite(root.telemetry.rollDeg) && isFinite(root.telemetry.pitchDeg) &&
                    isFinite(root.telemetry.yawDeg))
                       ? qsTr("R %1° · P %2° · Y %3°")
                             .arg(root.telemetry.rollDeg.toFixed(1))
                             .arg(root.telemetry.pitchDeg.toFixed(1))
                             .arg(root.telemetry.yawDeg.toFixed(1))
                       : root._unavailableReason
            valueColor: (root._linkLive && root.telemetry.attitudeValid)
                            ? VEGATheme.textPrimary
                            : VEGATheme.statusNeutral
            detail: qsTr("ATTITUDE #30 (rad converted to deg via VehicleFactGroup; 6-DOF Mahony estimator)")
            showDivider: true
        }

        VEGAKeyValueRow {
            objectName: "vegaFlightOps_altitudeRow"
            label: qsTr("Relative / Absolute Altitude")
            value: {
                if (!root._linkLive) {
                    return root._unavailableReason
                }
                let relStr = qsTr("AGL Unavailable")
                if (root.telemetry.relativeAltValid && isFinite(root.telemetry.relativeAltM)) {
                    relStr = qsTr("%1 m AGL").arg(root.telemetry.relativeAltM.toFixed(2))
                } else if (root.telemetry.pressureAltitudeValid && isFinite(root.telemetry.pressureAltM)) {
                    relStr = qsTr("%1 m Baro").arg(root.telemetry.pressureAltM.toFixed(2))
                }
                const absStr = (root.telemetry.absAltValid && isFinite(root.telemetry.absAltM))
                                   ? qsTr("%1 m MSL").arg(root.telemetry.absAltM.toFixed(2))
                                   : qsTr("MSL Unavailable")
                return qsTr("%1 · %2").arg(relStr).arg(absStr)
            }
            valueColor: (root._linkLive && (root.telemetry.relativeAltValid || root.telemetry.pressureAltitudeValid ||
                                            root.telemetry.absAltValid))
                            ? VEGATheme.textPrimary
                            : VEGATheme.statusNeutral
            detail: qsTr("AGL from GLOBAL_POSITION_INT #33 or DPS368 HIGHRES_IMU #105; MSL from GNSS 2D/3D fix")
            showDivider: true
        }

        VEGAKeyValueRow {
            objectName: "vegaFlightOps_speedRow"
            label: qsTr("Ground Speed & Airspeed")
            value: {
                if (!root._linkLive) {
                    return root._unavailableReason
                }
                const gsStr = (root.telemetry.groundSpeedValid && isFinite(root.telemetry.groundSpeedMs))
                                  ? qsTr("GS %1 m/s").arg(root.telemetry.groundSpeedMs.toFixed(2))
                                  : qsTr("GS Unavailable")
                const asStr = (root.telemetry.airspeedValid && isFinite(root.telemetry.airspeedMs))
                                  ? qsTr("AS %1 m/s").arg(root.telemetry.airspeedMs.toFixed(2))
                                  : qsTr("AS Unavailable")
                return qsTr("%1 · %2").arg(gsStr).arg(asStr)
            }
            valueColor: (root._linkLive && (root.telemetry.groundSpeedValid || root.telemetry.airspeedValid))
                            ? VEGATheme.textPrimary
                            : VEGATheme.statusNeutral
            detail: qsTr("Ground speed from GPS_RAW_INT.vel when fixed; VFR_HUD #74 airspeed is not emitted (never substituted)")
            showDivider: true
        }

        VEGAKeyValueRow {
            objectName: "vegaFlightOps_gnssRow"
            label: qsTr("GNSS Fix / Satellites / Position")
            value: {
                if (!root._linkLive) {
                    return root._unavailableReason
                }
                if (!root.telemetry.gnssTelemetryValid) {
                    return qsTr("Unavailable")
                }
                if (!root.telemetry.gnssDetected) {
                    return qsTr("No GNSS Receiver")
                }
                const sats = root.telemetry.gnssSatellites >= 0 ? String(root.telemetry.gnssSatellites) : qsTr("--")
                if (!root.telemetry.gnssFixValid || !isFinite(root.telemetry.gnssLat) || !isFinite(root.telemetry.gnssLon)) {
                    return qsTr("%1 · %2 sats").arg(root.telemetry.gnssFixLabel).arg(sats)
                }
                return qsTr("%1 · %2 sats (%3, %4)")
                    .arg(root.telemetry.gnssFixLabel)
                    .arg(sats)
                    .arg(root.telemetry.gnssLat.toFixed(5))
                    .arg(root.telemetry.gnssLon.toFixed(5))
            }
            valueColor: (root._linkLive && root.telemetry.gnssFixValid &&
                         isFinite(root.telemetry.gnssLat) && isFinite(root.telemetry.gnssLon))
                            ? VEGATheme.statusHealthy
                            : ((root._linkLive && root.telemetry.gnssDetected) ? VEGATheme.statusWarning : VEGATheme.statusNeutral)
            detail: qsTr("GPS_RAW_INT #24 from uBlox NMEA-0183 UART1 receiver (INT32_MAX sentinels rejected)")
            showDivider: true
        }

        VEGAKeyValueRow {
            objectName: "vegaFlightOps_powerRow"
            label: qsTr("Battery & System Health")
            value: {
                if (!root._linkLive) {
                    return root._unavailableReason
                }
                const voltStr = (root.telemetry.batteryVoltageValid && isFinite(root.telemetry.batteryVoltageV))
                                    ? qsTr("%1 V").arg(root.telemetry.batteryVoltageV.toFixed(2))
                                    : qsTr("Voltage Unavailable")
                const hlthStr = root.telemetry.sysHealthValid
                                    ? root.telemetry.sysHealthLabel
                                    : root.telemetry.systemStatusLabel
                return qsTr("%1 · Current/SoC Unsupported · Health: %2").arg(voltStr).arg(hlthStr)
            }
            valueColor: !root._linkLive
                            ? VEGATheme.statusNeutral
                            : ((root.telemetry.sysHealthValid && root.telemetry.sysHealthCode >= 2)
                                   ? VEGATheme.statusFault
                                   : ((root.telemetry.sysHealthValid && root.telemetry.sysHealthCode === 1)
                                          ? VEGATheme.statusWarning
                                          : VEGATheme.textPrimary))
            detail: root._hasTelemetry && root.telemetry.linkActive
                        ? (root.telemetry.telemetryStale
                               ? qsTr("Telemetry Stale — no periodic HEARTBEAT/SYS_STATUS received within timeout")
                               : qsTr("Link Active · Comm errors %1 · Drop %2%")
                                     .arg(root.telemetry.commErrors)
                                     .arg(root.telemetry.commDropRatePct.toFixed(2)))
                        : qsTr("Link Inactive")
            showDivider: false
        }
    }

    // 2. Telemetry Integrity & Availability
    VEGACard {
        objectName: "vegaFlightOps_integrityCard"
        Layout.fillWidth: true
        title: qsTr("Telemetry Integrity & Availability")
        subtitle: qsTr("Freshness, per-message validity, GNSS fix quality, and explicitly unavailable measurements")

        VEGAKeyValueRow {
            objectName: "vegaFlightOps_linkFreshnessRow"
            label: qsTr("Link & Freshness")
            value: {
                if (!root._hasTelemetry) {
                    return qsTr("Unavailable")
                }
                if (!root.telemetry.linkActive) {
                    return qsTr("Link inactive")
                }
                const age = root.telemetry.telemetryAgeMs
                const ageText = age >= 0 ? qsTr("last message %1 ms ago").arg(age) : qsTr("no message yet")
                return root.telemetry.telemetryStale ? qsTr("Stale · %1").arg(ageText)
                                                     : qsTr("Fresh · %1").arg(ageText)
            }
            valueColor: (root._hasTelemetry && root._linkLive) ? VEGATheme.statusHealthy
                                                               : ((root._hasTelemetry && root.telemetry.telemetryStale)
                                                                      ? VEGATheme.statusWarning
                                                                      : VEGATheme.statusNeutral)
            detail: qsTr("Freshness watchdog runs on the shared telemetry model; a live link with a suspended stream is reported as stale, not disconnected")
            showDivider: true
        }

        VEGAKeyValueRow {
            objectName: "vegaFlightOps_sensorValidityRow"
            label: qsTr("Sensor Validity")
            value: {
                if (!root._hasTelemetry) {
                    return qsTr("Unavailable")
                }
                return qsTr("Attitude %1 · IMU %2 · Baro %3 · RC %4 · Servo %5 · Health %6")
                    .arg(root.telemetry.attitudeValid ? qsTr("valid") : qsTr("unavailable"))
                    .arg(root.telemetry.imuTelemetryValid || root.telemetry.scaledImuValid ? qsTr("valid") : qsTr("unavailable"))
                    .arg(root.telemetry.baroTelemetryValid ? qsTr("valid") : qsTr("unavailable"))
                    .arg(root.telemetry.rcTelemetryValid ? qsTr("valid") : qsTr("unavailable"))
                    .arg(root.telemetry.servoTelemetryValid ? qsTr("valid") : qsTr("unavailable"))
                    .arg(root.telemetry.healthMetricsValid ? qsTr("valid") : qsTr("unavailable"))
            }
            detail: qsTr("Validity reflects received MAVLink fields only; it is not a calibration or hardware-health result")
            showDivider: true
        }

        VEGAKeyValueRow {
            objectName: "vegaFlightOps_fixQualityRow"
            label: qsTr("GNSS Fix Quality")
            value: {
                if (!root._hasTelemetry || !root.telemetry.gnssTelemetryValid) {
                    return qsTr("Unavailable")
                }
                if (!root.telemetry.gnssDetected) {
                    return qsTr("No receiver detected")
                }
                const sats = root.telemetry.gnssSatellites >= 0 ? String(root.telemetry.gnssSatellites) : qsTr("--")
                const hdop = isNaN(root.telemetry.gnssHdop) ? qsTr("HDOP unavailable")
                                                            : qsTr("HDOP %1").arg(root.telemetry.gnssHdop.toFixed(2))
                return qsTr("%1 · %2 satellites · %3").arg(root.telemetry.gnssFixLabel).arg(sats).arg(hdop)
            }
            detail: qsTr("Fix type, satellite count, and HDOP as reported by GPS_RAW_INT")
            showDivider: true
        }

        VEGAKeyValueRow {
            objectName: "vegaFlightOps_batteryMeasurementsRow"
            label: qsTr("Battery Measurements")
            value: {
                if (!root._linkLive) {
                    return root._unavailableReason
                }
                const volt = (root.telemetry.batteryVoltageValid && isFinite(root.telemetry.batteryVoltageV))
                                 ? qsTr("%1 V").arg(root.telemetry.batteryVoltageV.toFixed(2))
                                 : qsTr("Voltage unavailable")
                const current = (root.telemetry.batteryCurrentValid && isFinite(root.telemetry.batteryCurrentA))
                                    ? qsTr("%1 A").arg(root.telemetry.batteryCurrentA.toFixed(2))
                                    : qsTr("Current unsupported")
                const soc = root.telemetry.batteryRemainingValid
                                ? qsTr("%1 %").arg(root.telemetry.batteryRemainingPct)
                                : qsTr("SoC unsupported")
                return qsTr("%1 · %2 · %3").arg(volt).arg(current).arg(soc)
            }
            detail: qsTr("SYS_STATUS voltage only; firmware sends current -1 and remaining 255")
            showDivider: true
        }

        VEGAKeyValueRow {
            objectName: "vegaFlightOps_commStatsRow"
            label: qsTr("Communication & Link Integrity")
            value: {
                if (!root._hasTelemetry || !root.telemetry.linkActive) {
                    return qsTr("Unavailable")
                }
                const hostSummary = qsTr("Host %1 Hz · Loss %2% (%3)")
                                        .arg(root.telemetry.rxRateHz.toFixed(1))
                                        .arg(root.telemetry.hostLossPercent.toFixed(1))
                                        .arg(root.telemetry.hostLossCount)
                if (!root.telemetry.sysStatusValid) {
                    return hostSummary
                }
                return qsTr("%1 · FW Err %2 · CPU %3%")
                    .arg(hostSummary)
                    .arg(root.telemetry.commErrors)
                    .arg(root.telemetry.cpuLoadPct.toFixed(1))
            }
            detail: qsTr("Combines host MAVLink seq-gap loss tracking with firmware SYS_STATUS counters")
            showDivider: true
        }

        VEGAKeyValueRow {
            objectName: "vegaFlightOps_unavailableFieldsRow"
            label: qsTr("Explicitly Unavailable Fields")
            value: qsTr("Airspeed · Throttle · Climb rate · Battery current · State of charge · Magnetometer")
            valueColor: VEGATheme.statusNeutral
            detail: qsTr("VFR_HUD #74 is not emitted (no airspeed substitution), SYS_STATUS sends current=-1 / remaining=255, and MAG_SUPPORTED=0")
            showDivider: false
        }
    }

    // 3. Interactive Preflight Checklist
    VEGACard {
        objectName: "vegaFlightOps_preflightCard"
        Layout.fillWidth: true
        title: qsTr("Preflight Checklist")
        subtitle: qsTr("Live hardware readiness combined with operator safety sign-off")

        VEGAKeyValueRow {
            label: qsTr("Telemetry & Sensors (IMU / Baro)")
            value: (root._linkLive && root.telemetry.imuTelemetryValid && root.telemetry.baroTelemetryValid)
                       ? qsTr("Passing")
                       : qsTr("Pending / Unhealthy")
            valueColor: (root._linkLive && root.telemetry.imuTelemetryValid && root.telemetry.baroTelemetryValid)
                            ? VEGATheme.statusHealthy
                            : VEGATheme.statusWarning
            showDivider: true
        }

        VEGAKeyValueRow {
            label: qsTr("Pre-Arm Mask (PREARM_MSK)")
            value: (root._linkLive && root.telemetry.prearmMaskValid)
                       ? (root.telemetry.prearmMask === 0
                              ? qsTr("0x0000 · Clear")
                              : qsTr("0x%1 · %2 blocker(s)")
                                    .arg(root.telemetry.prearmMask.toString(16).toUpperCase().padStart(4, "0"))
                                    .arg(root.telemetry.prearmBlockers.length))
                       : root._unavailableReason
            valueColor: root._prearmClear ? VEGATheme.statusHealthy : VEGATheme.statusWarning
            showDivider: true
        }

        VEGAKeyValueRow {
            label: qsTr("Arming Interlocks (MOTOR_ENABLE / FLIGHT_UNLOCK)")
            value: qsTr("MOTOR_ENABLE=%1 · FLIGHT_UNLOCK=%2")
                       .arg(root._motorEnabled ? 1 : 0)
                       .arg(root._flightUnlocked ? 1 : 0)
            valueColor: (root._motorEnabled && root._flightUnlocked) ? VEGATheme.statusHealthy : VEGATheme.statusWarning
            showDivider: true
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: VEGATheme.rowSpacing * 1.4

            QGCCheckBox {
                objectName: "vegaFlightOps_chkArea"
                Layout.fillWidth: true
                text: qsTr("Flight perimeter clear and wind/weather within safe operating envelope")
                checked: root._chkAreaClear
                onClicked: root._chkAreaClear = checked
            }

            QGCCheckBox {
                objectName: "vegaFlightOps_chkFrame"
                Layout.fillWidth: true
                text: qsTr("Propellers, fasteners, battery strap, and GPS mast inspected and secure")
                checked: root._chkAirframeSecured
                onClicked: root._chkAirframeSecured = checked
            }

            QGCCheckBox {
                objectName: "vegaFlightOps_chkAbort"
                Layout.fillWidth: true
                text: qsTr("RC kill/mode switch and Abort (185) recovery plan verified")
                checked: root._chkKillSwitchReady
                onClicked: root._chkKillSwitchReady = checked
            }
        }
    }

    // 4. Arming, Flight Operations & Abort Controls
    VEGACard {
        objectName: "vegaFlightOps_commandsCard"
        Layout.fillWidth: true
        title: qsTr("Arming, Flight Commands & Emergency Termination")
        subtitle: qsTr("QGC preconditions mirror control-loop inputs and do not replace firmware validation. Force Arm (21196) and Loiter position hold are disabled.")

        Flow {
            Layout.fillWidth: true
            spacing: VEGATheme.controlGap

            QGCButton {
                objectName: "vegaFlightOps_btnArm"
                text: qsTr("Arm Vehicle")
                primary: root._canNormalArm
                enabled: root._canNormalArm
                onClicked: {
                    if (root.activeVehicle) {
                        root.activeVehicle.sendMavCommand(root.activeVehicle.defaultComponentId(), 400, true, 1.0, 0.0)
                    }
                }
            }

            QGCButton {
                objectName: "vegaFlightOps_btnForceArm"
                text: qsTr("Force Arm Disabled")
                enabled: false
                onClicked: {}
            }

            QGCButton {
                objectName: "vegaFlightOps_btnDisarm"
                text: qsTr("Disarm")
                enabled: root._canDisarm
                onClicked: {
                    if (root.activeVehicle) {
                        root.activeVehicle.sendMavCommand(root.activeVehicle.defaultComponentId(), 400, true, 0.0, 0.0)
                    }
                }
            }

            QGCButton {
                objectName: "vegaFlightOps_btnTakeoff"
                text: qsTr("Takeoff")
                enabled: root._canTakeoff
                onClicked: {
                    if (root.activeVehicle && root._canTakeoff) {
                        root.activeVehicle.guidedModeTakeoff(2.5)
                    }
                }
            }

            QGCButton {
                objectName: "vegaFlightOps_btnHold"
                text: qsTr("Position Hold Not Implemented")
                enabled: false
                onClicked: {}
            }

            QGCButton {
                objectName: "vegaFlightOps_btnLand"
                text: qsTr("Land")
                enabled: root._canLand
                onClicked: {
                    if (root.activeVehicle && root._canLand) {
                        root.activeVehicle.guidedModeLand()
                    }
                }
            }

            QGCButton {
                objectName: "vegaFlightOps_btnRtl"
                text: qsTr("Return Home")
                enabled: root._canRtl
                onClicked: {
                    if (root.activeVehicle && root._canRtl) {
                        root.activeVehicle.guidedModeRTL(false)
                    }
                }
            }

            QGCButton {
                objectName: "vegaFlightOps_btnAbort"
                text: qsTr("Abort / Terminate (185)")
                enabled: root._canAbort
                onClicked: abortFlightDialog.open()
            }
        }

        ColumnLayout {
            objectName: "vegaFlightOps_commandStatusList"
            Layout.fillWidth: true
            spacing: 0

            VEGAKeyValueRow {
                objectName: "vegaFlightOps_armReasonRow"
                label: qsTr("Arm (400, p2=0)")
                value: root._normalArmStatusText()
                valueColor: root._canNormalArm ? VEGATheme.statusInfo : VEGATheme.statusWarning
                showDivider: true
            }

            VEGAKeyValueRow {
                objectName: "vegaFlightOps_forceArmReasonRow"
                label: qsTr("Force Arm (400, p2=21196)")
                value: qsTr("[Firmware/Policy] Disabled: bypasses both FLIGHT_UNLOCK and PREARM_MSK (only MOTOR_ENABLE != 0 checked)")
                valueColor: VEGATheme.statusNeutral
                detail: qsTr("Blocked in normal Flight Ops UI; command 400 with p2=21196 is never sent from this page.")
                showDivider: true
            }

            VEGAKeyValueRow {
                objectName: "vegaFlightOps_takeoffReasonRow"
                label: qsTr("Takeoff (22)")
                value: root._takeoffStatusText()
                valueColor: root._canTakeoff ? VEGATheme.statusInfo : VEGATheme.statusNeutral
                detail: qsTr("Requires fresh HEARTBEAT, armed state, valid attitude, healthy baro, and valid relative altitude.")
                showDivider: true
            }

            VEGAKeyValueRow {
                objectName: "vegaFlightOps_loiterReasonRow"
                label: qsTr("Loiter / Position Hold (176)")
                value: qsTr("[Firmware] Unavailable: Position Hold Not Implemented")
                valueColor: VEGATheme.statusNeutral
                detail: qsTr("Firmware accepts VEGA_MODE_LOITER (mode 2) but falls through to RC passthrough; command 176 is never sent here.")
                showDivider: true
            }

            VEGAKeyValueRow {
                objectName: "vegaFlightOps_landReasonRow"
                label: qsTr("Land (21)")
                value: root._landStatusText()
                valueColor: root._canLand ? VEGATheme.statusInfo : VEGATheme.statusNeutral
                detail: qsTr("QGC preconditions prevent unguarded requests because FW handler checks armed only; does not replace FW validation.")
                showDivider: true
            }

            VEGAKeyValueRow {
                objectName: "vegaFlightOps_rtlReasonRow"
                label: qsTr("Return Home / RTL (20)")
                value: root._rtlStatusText()
                valueColor: root._canRtl ? VEGATheme.statusInfo : VEGATheme.statusNeutral
                detail: qsTr("Requires fresh HEARTBEAT, armed, valid attitude, healthy baro, valid relative alt, GNSS 3D fix, and valid home.")
                showDivider: true
            }

            VEGAKeyValueRow {
                objectName: "vegaFlightOps_abortReasonRow"
                label: qsTr("Abort / Terminate (185)")
                value: root._abortStatusText()
                valueColor: root._canAbort ? VEGATheme.statusWarning : VEGATheme.statusNeutral
                detail: qsTr("Disarms immediately and cuts motor outputs to idle; does NOT guarantee a safe landing if airborne.")
                showDivider: true
            }

            VEGAKeyValueRow {
                objectName: "vegaFlightOps_setHomeReasonRow"
                label: qsTr("Set Home Here (179)")
                value: root._setHomeStatusText()
                valueColor: root._canSetHome ? VEGATheme.statusInfo : VEGATheme.statusNeutral
                showDivider: true
            }
        }

        Flow {
            Layout.fillWidth: true
            spacing: VEGATheme.controlGap

            QGCButton {
                objectName: "vegaFlightOps_btnQueryVersion"
                text: qsTr("Query AUTOPILOT_VERSION")
                enabled: root._linkLive
                onClicked: {
                    if (root.telemetry) {
                        root.telemetry.requestAutopilotCapabilities()
                    }
                }
            }

            QGCButton {
                objectName: "vegaFlightOps_btnQuerySysStatus"
                text: qsTr("Request SYS_STATUS")
                enabled: root._linkLive
                onClicked: {
                    if (root.telemetry) {
                        root.telemetry.requestTelemetrySnapshot(1)
                    }
                }
            }

            QGCButton {
                objectName: "vegaFlightOps_btnDownloadMission"
                text: qsTr("Sync Mission Count")
                enabled: root._linkLive
                onClicked: {
                    if (root.telemetry) {
                        root.telemetry.refreshMissionFromVehicle()
                    }
                }
            }

            QGCButton {
                objectName: "vegaFlightOps_btnSetHome"
                text: qsTr("Set Home Here (179)")
                enabled: root._canSetHome
                onClicked: {
                    if (root.activeVehicle && root._canSetHome) {
                        root.activeVehicle.sendMavCommand(root.activeVehicle.defaultComponentId(), 179, true, 1.0)
                    }
                }
            }
        }

        VEGAKeyValueRow {
            objectName: "vegaFlightOps_lastCmdRow"
            label: qsTr("Last Command Result")
            value: (root._hasTelemetry && root.telemetry.commandHistory.length > 0)
                       ? qsTr("[%1] %2 — %3")
                             .arg(root.telemetry.commandHistory[0].resultLabel)
                             .arg(root.telemetry.commandHistory[0].commandName)
                             .arg(root.telemetry.commandHistory[0].detail)
                       : qsTr("No command sent in this session")
            valueColor: (root._hasTelemetry && root.telemetry.commandHistory.length > 0)
                            ? (root.telemetry.commandHistory[0].isError
                                   ? VEGATheme.statusFault
                                   : VEGATheme.statusInfo)
                            : VEGATheme.statusNeutral
            detail: qsTr("COMMAND_ACK (#77) ACCEPTED confirms handler receipt only — physical execution is unverified until telemetry confirms.")
            showDivider: false
        }
    }

    // 5. Mission SRAM Sync & Telemetry Logging
    VEGACard {
        objectName: "vegaFlightOps_missionLogCard"
        Layout.fillWidth: true
        title: qsTr("Mission Protocol (RAM Capacity: %1 / 50) & Telemetry Logging")
                   .arg(root._hasTelemetry ? root.telemetry.missionItemCount : 0)
        subtitle: qsTr("Download, clear, verify, and set current waypoint in VEGA 50-item SRAM mission buffer")

        VEGAKeyValueRow {
            objectName: "vegaFlightOps_missionStatusRow"
            label: qsTr("Vehicle Mission Protocol")
            value: root._hasTelemetry
                       ? qsTr("%1 · %2 / 50 items").arg(root.telemetry.missionSyncStatus).arg(root.telemetry.missionItemCount)
                       : qsTr("Unavailable")
            detail: root._hasTelemetry && root.telemetry.missionLastError !== ""
                        ? root.telemetry.missionLastError
                        : qsTr("RAM holds up to 50 MISSION_INT items (including DO_SET_HOME); cleared on reboot.")
            showDivider: true
        }

        Flow {
            Layout.fillWidth: true
            spacing: VEGATheme.controlGap

            QGCButton {
                objectName: "vegaFlightOps_btnMissionDownload"
                text: qsTr("Download Mission")
                enabled: Boolean(root._linkLive && root.activeVehicle && root.activeVehicle.missionManager &&
                                 !root.activeVehicle.missionManager.inProgress)
                onClicked: root.activeVehicle.missionManager.loadFromVehicle()
            }

            QGCButton {
                objectName: "vegaFlightOps_btnMissionClear"
                text: qsTr("Clear Vehicle Mission")
                enabled: Boolean(root._hbLive && !root.telemetry.armed && root.activeVehicle &&
                                 root.activeVehicle.missionManager && !root.activeVehicle.missionManager.inProgress)
                onClicked: root.activeVehicle.missionManager.removeAll()
            }

            QGCButton {
                objectName: "vegaFlightOps_btnMissionSetCurrent"
                text: qsTr("Set Waypoint #0 Current (41)")
                enabled: Boolean(root._linkLive && root.activeVehicle && root.telemetry &&
                                 root.telemetry.missionItemCount > 0)
                onClicked: root.activeVehicle.setCurrentMissionSequence(0)
            }
        }

        VEGAKeyValueRow {
            objectName: "vegaFlightOps_tlogStatusRow"
            label: qsTr("QGC MAVLink .tlog Recording")
            value: root._hasTelemetry ? root.telemetry.tlogStatusLabel : qsTr("Unavailable")
            detail: qsTr("Native QGC MAVLinkProtocol records raw VEGA streams; STATUSTEXT diagnostics also captured below")
            showDivider: false
        }
    }

    // 6. Color-Coded STATUSTEXT Feed
    VEGACard {
        objectName: "vegaFlightOps_statusFeedCard"
        Layout.fillWidth: true
        title: qsTr("Vehicle STATUSTEXT Feed")
        subtitle: qsTr("Live severity-coded autopilot diagnostic messages")

        QGCLabel {
            Layout.fillWidth: true
            visible: !root._hasTelemetry || root.telemetry.healthLogCount === 0
            text: qsTr("No STATUSTEXT messages received yet.")
            color: VEGATheme.muted
            font.pointSize: ScreenTools.smallFontPointSize
        }

        Repeater {
            model: root._hasTelemetry ? root.telemetry.healthLog : []

            RowLayout {
                id: stRow
                required property var modelData
                Layout.fillWidth: true
                spacing: VEGATheme.controlGap

                QGCLabel {
                    text: "[" + stRow.modelData.severityLabel + "]"
                    color: root._statusSeverityColor(stRow.modelData.severityLabel)
                    font.pointSize: ScreenTools.smallFontPointSize
                    font.bold: true
                }

                QGCLabel {
                    text: stRow.modelData.timestamp
                    color: VEGATheme.muted
                    font.pointSize: ScreenTools.smallFontPointSize
                }

                QGCLabel {
                    Layout.fillWidth: true
                    text: stRow.modelData.text
                    color: root._statusSeverityColor(stRow.modelData.severityLabel)
                    font.pointSize: ScreenTools.smallFontPointSize
                    wrapMode: Text.WordWrap
                }
            }
        }
    }

    Dialog {
        id: abortFlightDialog
        objectName: "vegaFlightOps_abortDialog"
        title: qsTr("Confirm Flight Termination (MAV_CMD_DO_FLIGHTTERMINATION 185)")
        width: Math.min(root.width * 0.7, ScreenTools.defaultFontPixelWidth * 56)
        modal: true
        standardButtons: Dialog.Yes | Dialog.Cancel

        onAccepted: {
            if (root.activeVehicle) {
                root.activeVehicle.sendMavCommand(root.activeVehicle.defaultComponentId(), 185, true, 1.0)
            }
        }

        contentItem: QGCLabel {
            text: qsTr("This sends MAV_CMD_DO_FLIGHTTERMINATION (185), immediately disarming the autopilot, clearing any active motor test, switching to Stabilize, and cutting motor outputs to idle. WARNING: Emergency termination cuts propulsion immediately and does NOT guarantee a safe landing if airborne.")
            color: VEGATheme.errorText
            wrapMode: Text.WordWrap
        }
    }

    // 5. Command Result & Reliability History
    VEGACard {
        objectName: "vegaFlightOps_historyCard"
        Layout.fillWidth: true
        title: qsTr("MAVLink Command Result History")
        subtitle: qsTr("Recent COMMAND_ACK, timeout, retry, and duplicate-command diagnostics")

        RowLayout {
            Layout.fillWidth: true
            spacing: VEGATheme.controlGap

            QGCLabel {
                objectName: "vegaFlightOps_historyCountLabel"
                Layout.fillWidth: true
                text: root._hasTelemetry
                          ? qsTr("%1 command result(s) · Unexpected/duplicate: %2")
                                .arg(root.telemetry.commandHistoryCount)
                                .arg(root.telemetry.unexpectedAckCount)
                          : qsTr("No telemetry model")
                color: VEGATheme.textSecondary
                font.pointSize: ScreenTools.smallFontPointSize
            }

            QGCButton {
                objectName: "vegaFlightOps_clearHistoryBtn"
                text: qsTr("Clear")
                enabled: root._hasTelemetry && (root.telemetry.commandHistoryCount > 0 || root.telemetry.unexpectedAckCount > 0)
                onClicked: {
                    if (root.telemetry) {
                        root.telemetry.clearCommandHistory()
                    }
                }
            }
        }

        ColumnLayout {
            objectName: "vegaFlightOps_historyList"
            Layout.fillWidth: true
            spacing: VEGATheme.cardBodySpacing * 0.8

            QGCLabel {
                Layout.fillWidth: true
                visible: !root._hasTelemetry || root.telemetry.commandHistoryCount === 0
                text: qsTr("No VEGA MAV_CMD command results recorded in this session.")
                color: VEGATheme.muted
                font.pointSize: ScreenTools.smallFontPointSize
                wrapMode: Text.WordWrap
            }

            Repeater {
                model: root._hasTelemetry ? root.telemetry.commandHistory : []

                Rectangle {
                    id: cmdCard
                    required property var modelData
                    Layout.fillWidth: true
                    implicitHeight: cmdCol.implicitHeight + VEGATheme.cardHeaderPaddingV
                    color: VEGATheme.bgInset
                    border.width: 1
                    border.color: VEGATheme.borderDivider
                    radius: ScreenTools.defaultBorderRadius

                    Rectangle {
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        width: 2
                        color: cmdCard.modelData.isError ? VEGATheme.statusFault : VEGATheme.statusInfo
                    }

                    ColumnLayout {
                        id: cmdCol
                        anchors.fill: parent
                        anchors.leftMargin: VEGATheme.cardPadding * 0.75 + 2
                        anchors.rightMargin: VEGATheme.cardPadding * 0.75
                        anchors.topMargin: VEGATheme.cardHeaderPaddingV * 0.5
                        anchors.bottomMargin: VEGATheme.cardHeaderPaddingV * 0.5
                        spacing: VEGATheme.rowSpacing

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: ScreenTools.defaultFontPixelWidth * 0.6

                            QGCLabel {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                text: qsTr("[%1] %2").arg(cmdCard.modelData.resultLabel).arg(cmdCard.modelData.commandName)
                                color: cmdCard.modelData.isError ? VEGATheme.statusFault : VEGATheme.statusInfo
                                font.pointSize: ScreenTools.smallFontPointSize
                                font.bold: true
                                elide: Text.ElideRight
                            }

                            QGCLabel {
                                text: cmdCard.modelData.timestamp
                                color: VEGATheme.muted
                                font.pointSize: ScreenTools.smallFontPointSize
                            }
                        }

                        QGCLabel {
                            Layout.fillWidth: true
                            text: cmdCard.modelData.detail
                            color: VEGATheme.textPrimary
                            font.pointSize: ScreenTools.smallFontPointSize
                            wrapMode: Text.WordWrap
                        }
                    }
                }
            }
        }
    }
}
