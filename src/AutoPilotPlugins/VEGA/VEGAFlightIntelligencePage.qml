pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls

VEGAPageShell {
    id: root
    objectName: "vegaIntel_root"

    property var activeVehicle: null
    property var capabilities: null
    property var telemetry: null
    property var onboardLogController: null

    readonly property var _plugin: activeVehicle ? activeVehicle.autopilotPlugin : null
    readonly property var analytics: (_plugin && _plugin.analytics) ? _plugin.analytics : null
    readonly property var diagnostics: (_plugin && _plugin.diagnostics) ? _plugin.diagnostics : null
    readonly property var logAnalyzer: (_plugin && _plugin.logAnalyzer) ? _plugin.logAnalyzer : null
    readonly property var sdLogs: root.onboardLogController
                                      ? root.onboardLogController
                                      : (_plugin && _plugin.onboardLogController ? _plugin.onboardLogController : null)

    readonly property bool _linkLive: telemetry !== null && telemetry.linkActive
    readonly property bool _logAnalyzed: logAnalyzer !== null && logAnalyzer.analysisComplete

    function _severityColor(severity) {
        if (severity >= 2) {
            return VEGATheme.errorText
        }
        if (severity === 1) {
            return VEGATheme.warningText
        }
        return VEGATheme.textSecondary
    }

    function _severityLabel(severity) {
        if (severity === 2) {
            return qsTr("ERROR")
        }
        if (severity === 1) {
            return qsTr("WARNING")
        }
        return qsTr("INFO")
    }

    VEGAPageHeader {
        Layout.fillWidth: true
        title: qsTr("Flight Intelligence & Diagnostics")
        description: qsTr("Session analytics, vehicle health diagnostics, sensor / GNSS health, an event timeline, and offline telemetry log summaries.")
    }

    VEGAPhaseNoticeBanner {
        objectName: "vegaIntel_dataNotice"
        Layout.fillWidth: true
        title: qsTr("Measured Data Only — Nothing Is Synthesized")
        message: qsTr("Measured values come from MAVLink messages the firmware emits. Calculated values (duration, availability, speed statistics, altitude range) are labelled as calculated and only use valid, fresh samples. Unsupported VEGA measurements — airspeed, battery current, state of charge, magnetometer and calibration results — are shown as unavailable, and missing telemetry is never reported as a hardware fault.")
    }

    // 1. Session Analytics (Stage 5.1)
    VEGACard {
        objectName: "vegaIntel_analyticsCard"
        Layout.fillWidth: true
        title: qsTr("Session Analytics")
        subtitle: qsTr("Calculated from valid samples of the live telemetry model once per second")

        VEGAKeyValueRow {
            objectName: "vegaIntel_durationRow"
            label: qsTr("Session Duration (calculated)")
            value: root.analytics
                       ? qsTr("%1 s").arg(root.analytics.sessionDurationS)
                       : qsTr("Unavailable")
            detail: (root.analytics && root.analytics.sessionActive)
                        ? qsTr("Started %1 · %2 sample(s) · %3 fresh").arg(root.analytics.sessionStartTime)
                              .arg(root.analytics.sampleCount)
                              .arg(root.analytics.freshSampleCount)
                        : qsTr("No active vehicle link")
            showDivider: true
        }

        VEGAKeyValueRow {
            objectName: "vegaIntel_availabilityRow"
            label: qsTr("Telemetry Availability (calculated)")
            value: (root.analytics && root.analytics.sessionActive)
                       ? qsTr("%1 %").arg(root.analytics.availabilityPct.toFixed(1))
                       : qsTr("Unavailable")
            detail: root.analytics
                        ? qsTr("%1 stale period(s) · %2 s stale total · longest %3 s")
                              .arg(root.analytics.stalePeriodCount)
                              .arg((root.analytics.totalStaleMs / 1000).toFixed(1))
                              .arg((root.analytics.longestStaleMs / 1000).toFixed(1))
                        : qsTr("No analytics model")
            showDivider: true
        }

        VEGAKeyValueRow {
            objectName: "vegaIntel_speedRow"
            label: qsTr("GNSS Ground Speed (measured, statistics calculated)")
            value: (root.analytics && root.analytics.groundSpeedMeasured)
                       ? qsTr("avg %1 m/s · max %2 m/s")
                             .arg(root.analytics.groundSpeedAvgMs.toFixed(2))
                             .arg(root.analytics.groundSpeedMaxMs.toFixed(2))
                       : qsTr("Not measured")
            detail: (root.analytics && root.analytics.groundSpeedMeasured)
                        ? qsTr("%1 valid sample(s) from GPS_RAW_INT.vel with a fix. This is ground speed, not airspeed.").arg(root.analytics.groundSpeedSampleCount)
                        : qsTr("No valid GNSS fix sample. VEGA firmware does not emit VFR_HUD airspeed.")
            showDivider: true
        }

        VEGAKeyValueRow {
            objectName: "vegaIntel_altitudeRow"
            label: qsTr("Altitude Range (measured, change calculated)")
            value: (root.analytics && root.analytics.altitudeMeasured)
                       ? qsTr("%1 m → %2 m (Δ %3 m)")
                             .arg(root.analytics.altitudeMinM.toFixed(2))
                             .arg(root.analytics.altitudeMaxM.toFixed(2))
                             .arg(root.analytics.altitudeDeltaM.toFixed(2))
                       : qsTr("Not measured")
            detail: root.analytics ? root.analytics.altitudeSourceLabel : qsTr("No analytics model")
            showDivider: false
        }

        QGCLabel {
            objectName: "vegaIntel_summaryText"
            Layout.fillWidth: true
            text: root.analytics ? root.analytics.summaryText : qsTr("No analytics model")
            color: VEGATheme.textSecondary
            font.pointSize: ScreenTools.smallFontPointSize
            wrapMode: Text.WordWrap
        }

        QGCButton {
            objectName: "vegaIntel_resetBtn"
            text: qsTr("Reset Session Analytics")
            enabled: root.analytics !== null
            onClicked: {
                if (root.analytics) {
                    root.analytics.resetSession()
                }
            }
        }
    }

    // 2. Vehicle Health Diagnostics (Stage 5.3)
    VEGACard {
        objectName: "vegaIntel_diagnosticsCard"
        Layout.fillWidth: true
        title: qsTr("Vehicle Health Diagnostics")
        subtitle: qsTr("Categorized diagnostics with explicit evidence classification")

        QGCLabel {
            objectName: "vegaIntel_diagCount"
            Layout.fillWidth: true
            text: root.diagnostics
                      ? (root.diagnostics.overallStatusDetail + " " + qsTr("Severity levels: INFO, WARNING, ERROR."))
                      : qsTr("No diagnostics model")
            color: VEGATheme.textSecondary
            font.pointSize: ScreenTools.smallFontPointSize
            wrapMode: Text.WordWrap
        }

        ColumnLayout {
            objectName: "vegaIntel_diagList"
            Layout.fillWidth: true
            spacing: VEGATheme.cardBodySpacing * 0.8

            Repeater {
                model: root.diagnostics ? root.diagnostics.diagnostics : []

                Rectangle {
                    id: diagRow
                    required property var modelData
                    Layout.fillWidth: true
                    implicitHeight: diagCol.implicitHeight + VEGATheme.cardHeaderPaddingV
                    color: VEGATheme.bgInset
                    radius: ScreenTools.defaultBorderRadius
                    border.width: 1
                    border.color: VEGATheme.borderDivider

                    Rectangle {
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        width: 2
                        color: root._severityColor(diagRow.modelData.severity)
                    }

                    ColumnLayout {
                        id: diagCol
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
                                text: diagRow.modelData.severityLabel
                                color: root._severityColor(diagRow.modelData.severity)
                                font.pointSize: ScreenTools.smallFontPointSize
                                font.bold: true
                            }

                            QGCLabel {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                text: qsTr("%1 · %2 · %3")
                                          .arg(diagRow.modelData.id)
                                          .arg(diagRow.modelData.category)
                                          .arg(diagRow.modelData.status)
                                color: VEGATheme.textPrimary
                                font.pointSize: ScreenTools.smallFontPointSize
                                elide: Text.ElideRight
                            }

                            QGCLabel {
                                text: diagRow.modelData.timestamp
                                color: VEGATheme.muted
                                font.pointSize: ScreenTools.smallFontPointSize
                            }
                        }

                        QGCLabel {
                            Layout.fillWidth: true
                            text: diagRow.modelData.description
                            color: VEGATheme.textSecondary
                            font.pointSize: ScreenTools.smallFontPointSize
                            wrapMode: Text.WordWrap
                        }

                        QGCLabel {
                            Layout.fillWidth: true
                            text: qsTr("Evidence: %1").arg(diagRow.modelData.classification)
                            color: VEGATheme.muted
                            font.pointSize: ScreenTools.smallFontPointSize
                            wrapMode: Text.WordWrap
                        }
                    }
                }
            }
        }
    }

    // 3. Sensor & GNSS Health (Stage 5.4)
    VEGACard {
        objectName: "vegaIntel_sensorCard"
        Layout.fillWidth: true
        title: qsTr("Sensor & GNSS Health")
        subtitle: qsTr("Availability and validity only — no calibration, compass or accuracy values are inferred")

        VEGAKeyValueRow {
            objectName: "vegaIntel_gnssRow"
            label: qsTr("GNSS Fix Availability")
            value: {
                if (!root.telemetry || !root.telemetry.gnssTelemetryValid) {
                    return qsTr("Unavailable")
                }
                if (!root.telemetry.gnssDetected) {
                    return qsTr("No receiver detected")
                }
                const sats = root.telemetry.gnssSatellites >= 0 ? String(root.telemetry.gnssSatellites) : qsTr("--")
                return qsTr("%1 · %2 satellites").arg(root.telemetry.gnssFixLabel).arg(sats)
            }
            detail: qsTr("GPS_RAW_INT fix type and satellite count as reported by the external uBlox receiver")
            showDivider: true
        }

        VEGAKeyValueRow {
            objectName: "vegaIntel_gnssQualityRow"
            label: qsTr("Position, Altitude & HDOP Validity")
            value: {
                if (!root.telemetry) {
                    return qsTr("Unavailable")
                }
                const pos = root.telemetry.gnssFixValid
                                ? qsTr("%1, %2").arg(root.telemetry.gnssLat.toFixed(5)).arg(root.telemetry.gnssLon.toFixed(5))
                                : qsTr("Position invalid")
                const msl = root.telemetry.absAltValid ? qsTr("%1 m MSL").arg(root.telemetry.absAltM.toFixed(2)) : qsTr("MSL invalid")
                const hdop = isNaN(root.telemetry.gnssHdop) ? qsTr("HDOP unavailable") : qsTr("HDOP %1").arg(root.telemetry.gnssHdop.toFixed(2))
                return qsTr("%1 · %2 · %3").arg(pos).arg(msl).arg(hdop)
            }
            detail: qsTr("GNSS accuracy in metres is not reported by this firmware; HDOP is shown as received")
            showDivider: true
        }

        VEGAKeyValueRow {
            objectName: "vegaIntel_gnssLossRow"
            label: qsTr("GNSS Data Loss / Staleness")
            value: {
                if (!root.telemetry) {
                    return qsTr("Unavailable")
                }
                if (!root._linkLive) {
                    return qsTr("Link inactive")
                }
                return root.telemetry.telemetryStale ? qsTr("Telemetry stale") : qsTr("Fresh (%1 ms)").arg(root.telemetry.telemetryAgeMs)
            }
            detail: qsTr("Data loss is detected from the shared telemetry freshness watchdog, not from a fabricated sensor status")
            showDivider: true
        }

        VEGAKeyValueRow {
            objectName: "vegaIntel_imuRow"
            label: qsTr("IMU / Barometer / RC / Health Validity")
            value: {
                if (!root.telemetry) {
                    return qsTr("Unavailable")
                }
                return qsTr("IMU %1 · Baro %2 · RC %3 · Health metrics %4")
                    .arg(root.telemetry.imuTelemetryValid || root.telemetry.scaledImuValid ? qsTr("valid") : qsTr("unavailable"))
                    .arg(root.telemetry.baroTelemetryValid ? qsTr("valid") : qsTr("unavailable"))
                    .arg(root.telemetry.rcTelemetryValid ? qsTr("valid") : qsTr("unavailable"))
                    .arg(root.telemetry.healthMetricsValid ? qsTr("valid") : qsTr("unavailable"))
            }
            showDivider: true
        }

        VEGAKeyValueRow {
            objectName: "vegaIntel_unavailableRow"
            label: qsTr("Explicitly Unavailable Measurements")
            value: qsTr("Airspeed · Battery current · State of charge · Magnetometer · Onboard MicroSD logging · Calibration results")
            valueColor: VEGATheme.muted
            detail: qsTr("VFR_HUD is not emitted, SYS_STATUS sends current -1 / remaining 255, and VEGA Phase 1 exposes no magnetometer, MicroSD flight log stream, or calibration result message")
            showDivider: false
        }
    }

    // 3b. Scheduler Timing, Fault Counters, Link & Logging Status
    VEGACard {
        objectName: "vegaIntel_runtimeCard"
        Layout.fillWidth: true
        title: qsTr("Scheduler, Fault Counters & Logging")
        subtitle: qsTr("Measured CPU/loop telemetry, SYS_STATUS errors_count1..4, host MAVLink seq-gap loss, and .tlog / MicroSD status")

        VEGAKeyValueRow {
            objectName: "vegaIntel_cpuTimingRow"
            label: qsTr("CPU / Memory / Stack")
            value: {
                if (!root.telemetry || !root._linkLive) {
                    return qsTr("Unavailable")
                }
                const cpu = root.telemetry.cpuPctValid ? qsTr("%1%").arg(root.telemetry.cpuPct.toFixed(1)) : qsTr("--")
                const peak = root.telemetry.cpuPeakPctValid ? qsTr("peak %1%").arg(root.telemetry.cpuPeakPct.toFixed(1)) : qsTr("peak --")
                const ram = root.telemetry.ramPctValid ? qsTr("RAM %1%").arg(root.telemetry.ramPct.toFixed(1)) : qsTr("RAM --")
                const brdTemp = root.telemetry.boardTempValid ? qsTr(" · %1 °C").arg(root.telemetry.boardTempC.toFixed(1)) : ""
                return qsTr("%1 (%2) · %3%4").arg(cpu).arg(peak).arg(ram).arg(brdTemp)
            }
            detail: (root.telemetry && root._linkLive && root.telemetry.stackPeakValid)
                        ? qsTr("Stack peak %1 B").arg(root.telemetry.stackPeakBytes.toFixed(0))
                        : qsTr("Measured from CPU_PCT, CPU_PEAK, RAM_PCT, STK_PEAK, TMP_BRD")
            showDivider: true
        }

        VEGAKeyValueRow {
            objectName: "vegaIntel_loopTimingRow"
            label: qsTr("Loop Rate & Task Timing")
            value: {
                if (!root.telemetry || !root._linkLive || (!root.telemetry.loopHzValid && !root.telemetry.taskMaxValid)) {
                    return qsTr("Unavailable")
                }
                const hz = root.telemetry.loopHzValid ? qsTr("%1 Hz").arg(root.telemetry.loopHz.toFixed(1)) : qsTr("-- Hz")
                const maxUs = root.telemetry.taskMaxValid ? qsTr("max %1 us").arg(root.telemetry.taskMaxUs.toFixed(0)) : qsTr("max --")
                return qsTr("%1 · %2").arg(hz).arg(maxUs)
            }
            detail: (root.telemetry && root._linkLive)
                        ? qsTr("IMU %1 us · Baro %2 us · MAV RX %3 us · MAV TX %4 us")
                              .arg(root.telemetry.taskImuValid ? root.telemetry.taskImuUs.toFixed(0) : "--")
                              .arg(root.telemetry.taskBaroValid ? root.telemetry.taskBaroUs.toFixed(0) : "--")
                              .arg(root.telemetry.taskMavRxValid ? root.telemetry.taskMavRxUs.toFixed(0) : "--")
                              .arg(root.telemetry.taskMavTxValid ? root.telemetry.taskMavTxUs.toFixed(0) : "--")
                        : qsTr("Measured from LOOP_HZ, TASK_MAX, T_IMU, T_BARO, T_MAVRX, T_MAVTX")
            showDivider: true
        }

        VEGAKeyValueRow {
            objectName: "vegaIntel_sysErrorsRow"
            label: qsTr("Firmware Error Counters (SYS_STATUS)")
            value: (root.telemetry && root._linkLive && root.telemetry.sysStatusValid)
                       ? qsTr("I2C %1 · SPI/SD %2 · Overruns %3 · Breadcrumb %4")
                             .arg(root.telemetry.sysErrorsCount1)
                             .arg(root.telemetry.sysErrorsCount2)
                             .arg(root.telemetry.sysErrorsCount3)
                             .arg(root.telemetry.sysErrorsCount4)
                       : qsTr("Unavailable")
            valueColor: (root.telemetry && root._linkLive && root.telemetry.sysStatusValid &&
                         (root.telemetry.sysErrorsCount1 > 0 || root.telemetry.sysErrorsCount2 > 0 ||
                          root.telemetry.sysErrorsCount3 > 0 || root.telemetry.sysErrorsCount4 > 0))
                            ? VEGATheme.warningText
                            : VEGATheme.textPrimary
            detail: qsTr("errors_count1 (I2C recovery), errors_count2 (SPI/SD), errors_count3 (loop overruns), errors_count4 (prior breadcrumb reset)")
            showDivider: true
        }

        VEGAKeyValueRow {
            objectName: "vegaIntel_hostLinkRow"
            label: qsTr("Host MAVLink Stream Loss & Jitter")
            value: (root.telemetry && root._linkLive)
                       ? qsTr("%1 Hz · Loss %2% (%3/%4) · HB %5±%6 ms")
                             .arg(root.telemetry.rxRateHz.toFixed(1))
                             .arg(root.telemetry.hostLossPercent.toFixed(1))
                             .arg(root.telemetry.hostLossCount)
                             .arg(root.telemetry.hostRxCount + root.telemetry.hostLossCount)
                             .arg(root.telemetry.heartbeatIntervalMs.toFixed(0))
                             .arg(root.telemetry.heartbeatJitterMs.toFixed(1))
                       : qsTr("Unavailable")
            valueColor: (root.telemetry && root._linkLive && root.telemetry.hostLossPercent >= 5.0)
                            ? VEGATheme.warningText
                            : VEGATheme.textPrimary
            detail: qsTr("Computed on the QGC host from incoming MAVLink message sequence gaps and heartbeat intervals")
            showDivider: true
        }

        VEGAKeyValueRow {
            objectName: "vegaIntel_tlogStatusRow"
            label: qsTr("Host Telemetry Log (.tlog)")
            value: root.telemetry ? root.telemetry.tlogStatusLabel : qsTr("Unavailable")
            detail: qsTr("QGC records raw incoming MAVLink telemetry streams when enabled in Application Settings")
            showDivider: true
        }

        VEGAKeyValueRow {
            objectName: "vegaIntel_onboardLogRow"
            label: qsTr("Onboard Logging (MicroSD)")
            value: (root.telemetry && root.telemetry.sdStatusValid)
                       ? (root.telemetry.storSeqValid
                              ? qsTr("%1 · seq %2").arg(root.telemetry.sdStatusLabel).arg(root.telemetry.storSeq)
                              : root.telemetry.sdStatusLabel)
                       : qsTr("No MicroSD detected")
            showStatus: true
            statusObjectName: "vegaIntel_onboardLogBadge"
            statusState: (root.telemetry && root.telemetry.sdStatusValid && root.telemetry.sdStatus >= 1 &&
                          root.telemetry.sdStatus !== 3)
                             ? VEGACapabilityModel.Available
                             : VEGACapabilityModel.NotDetected
            detail: (root.telemetry && root.telemetry.sdStatusValid && root.telemetry.sdStatus >= 1)
                        ? qsTr("MicroSD flight logging active via MAVLink LOG_* (#117–#122)")
                        : qsTr("No MicroSD card detected or SD_STATUS = 0")
            showDivider: false
        }
    }

    // 3b. MicroSD Onboard Flight Logs (#117..#122)
    VEGACard {
        objectName: "vegaIntel_sdLogsCard"
        Layout.fillWidth: true
        title: qsTr("MicroSD Onboard Flight Logs (MAVLink #117–#122)")
        subtitle: root.sdLogs ? root.sdLogs.sdStateLabel : qsTr("Log controller unavailable")

        RowLayout {
            Layout.fillWidth: true
            spacing: VEGATheme.controlGap

            QGCButton {
                objectName: "vegaIntel_sdRefreshBtn"
                text: (root.sdLogs && root.sdLogs.requestingList) ? qsTr("Listing...") : qsTr("Refresh Logs (#117)")
                enabled: root.sdLogs !== null && root._linkLive && root.telemetry && !root.telemetry.armed &&
                         !root.sdLogs.requestingList && !root.sdLogs.downloading
                onClicked: root.sdLogs.refreshLogs()
            }

            QGCButton {
                objectName: "vegaIntel_sdEraseBtn"
                text: qsTr("Erase All Logs (#121)")
                enabled: root.sdLogs !== null && root._linkLive && root.telemetry && !root.telemetry.armed &&
                         !root.sdLogs.requestingList && !root.sdLogs.downloading && root.sdLogs.logCount > 0
                onClicked: root.sdLogs.eraseAllLogs()
            }

            QGCButton {
                objectName: "vegaIntel_sdCancelBtn"
                text: qsTr("Cancel (#122)")
                enabled: root.sdLogs !== null && (root.sdLogs.requestingList || root.sdLogs.downloading)
                onClicked: root.sdLogs.cancelTransfer()
            }

            Item { Layout.fillWidth: true }

            QGCLabel {
                text: root.sdLogs ? qsTr("%1 log(s)").arg(root.sdLogs.logCount) : ""
                color: VEGATheme.textSecondary
                font.pointSize: ScreenTools.smallFontPointSize
            }
        }

        ProgressBar {
            Layout.fillWidth: true
            visible: root.sdLogs !== null && root.sdLogs.downloading
            from: 0
            to: 1
            value: root.sdLogs ? root.sdLogs.downloadProgress : 0
        }

        QGCLabel {
            objectName: "vegaIntel_sdStatusText"
            Layout.fillWidth: true
            visible: root.sdLogs !== null && (root.sdLogs.errorString !== "" || root.sdLogs.statusMessage !== "")
            text: root.sdLogs ? (root.sdLogs.errorString !== "" ? root.sdLogs.errorString : root.sdLogs.statusMessage) : ""
            color: (root.sdLogs && root.sdLogs.errorString !== "") ? VEGATheme.errorText : VEGATheme.textSecondary
            font.pointSize: ScreenTools.smallFontPointSize
            wrapMode: Text.WordWrap
        }

        QGCLabel {
            objectName: "vegaIntel_sdNoLogsLabel"
            Layout.fillWidth: true
            visible: !root.sdLogs || root.sdLogs.logCount === 0
            text: (root.sdLogs && !root.sdLogs.sdDetected)
                      ? qsTr("No MicroSD detected (SD_STATUS = 0). Insert a FAT32 MicroSD card to record or download onboard logs.")
                      : qsTr("No MicroSD flight logs listed yet. Click Refresh Logs (#117) while disarmed.")
            color: VEGATheme.muted
            font.pointSize: ScreenTools.smallFontPointSize
            wrapMode: Text.WordWrap
        }

        Repeater {
            model: root.sdLogs ? root.sdLogs.entries : []

            Rectangle {
                id: sdRow
                required property var modelData
                Layout.fillWidth: true
                implicitHeight: sdInner.implicitHeight + VEGATheme.cardPadding * 0.55
                color: VEGATheme.bgInset
                border.width: 1
                border.color: VEGATheme.borderDivider
                radius: ScreenTools.defaultBorderRadius

                RowLayout {
                    id: sdInner
                    anchors.fill: parent
                    anchors.margins: VEGATheme.cardPadding * 0.4
                    spacing: VEGATheme.controlGap

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1

                        QGCLabel {
                            text: qsTr("Log #%1 · %2").arg(sdRow.modelData.id).arg(sdRow.modelData.sizeLabel)
                            font.bold: true
                        }

                        QGCLabel {
                            text: qsTr("%1 · %2").arg(sdRow.modelData.timeLabel).arg(sdRow.modelData.status)
                            color: VEGATheme.textSecondary
                            font.pointSize: ScreenTools.smallFontPointSize
                        }
                    }

                    QGCButton {
                        objectName: "vegaIntel_sdDownload_" + sdRow.modelData.id
                        text: qsTr("Download")
                        enabled: root.sdLogs !== null && root._linkLive && root.telemetry && !root.telemetry.armed &&
                                 !root.sdLogs.downloading && !root.sdLogs.requestingList
                        onClicked: root.sdLogs.downloadLog(sdRow.modelData.id)
                    }
                }
            }
        }
    }

    // 4. Diagnostic History & Event Timeline (Stage 5.6)
    VEGACard {
        objectName: "vegaIntel_timelineCard"
        Layout.fillWidth: true
        title: qsTr("Event Timeline")
        subtitle: qsTr("Chronological session events, newest last; state changes recorded once")

        RowLayout {
            Layout.fillWidth: true
            spacing: VEGATheme.controlGap

            QGCLabel {
                objectName: "vegaIntel_eventCount"
                Layout.fillWidth: true
                text: root.diagnostics
                          ? qsTr("%1 event(s) · session events and diagnostics share the telemetry model").arg(root.diagnostics.eventCount)
                          : qsTr("No diagnostics model")
                color: VEGATheme.textSecondary
                font.pointSize: ScreenTools.smallFontPointSize
            }

            QGCButton {
                objectName: "vegaIntel_clearEventsBtn"
                text: qsTr("Clear Timeline")
                enabled: root.diagnostics !== null && root.diagnostics.eventCount > 0
                onClicked: {
                    if (root.diagnostics) {
                        root.diagnostics.clearEvents()
                    }
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: ScreenTools.defaultFontPixelHeight * 0.25

            QGCLabel {
                Layout.fillWidth: true
                visible: !root.diagnostics || root.diagnostics.eventCount === 0
                text: qsTr("No events recorded in this session.")
                color: VEGATheme.muted
                font.pointSize: ScreenTools.smallFontPointSize
                wrapMode: Text.WordWrap
            }

            Repeater {
                model: root.diagnostics ? root.diagnostics.events : []

                ColumnLayout {
                    id: eventBlock
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: ScreenTools.defaultFontPixelHeight * 0.2

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 1
                        color: VEGATheme.borderDivider
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: ScreenTools.defaultFontPixelWidth * 0.6

                        Rectangle {
                            implicitWidth: ScreenTools.defaultFontPixelWidth * 8.2
                            implicitHeight: eventSevLabel.implicitHeight + ScreenTools.defaultFontPixelHeight * 0.22
                            color: "transparent"

                            QGCLabel {
                                id: eventSevLabel
                                anchors.centerIn: parent
                                text: root._severityLabel(eventBlock.modelData.severity)
                                color: root._severityColor(eventBlock.modelData.severity)
                                font.pointSize: ScreenTools.smallFontPointSize * 0.85
                                font.bold: true
                            }
                        }

                        QGCLabel {
                            text: eventBlock.modelData.timestamp
                            color: VEGATheme.muted
                            font.pointSize: ScreenTools.smallFontPointSize
                        }

                        QGCLabel {
                            text: eventBlock.modelData.category
                            color: VEGATheme.accent
                            font.pointSize: ScreenTools.smallFontPointSize
                            font.bold: true
                        }

                        QGCLabel {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            text: eventBlock.modelData.description
                            color: VEGATheme.textSecondary
                            font.pointSize: ScreenTools.smallFontPointSize
                            wrapMode: Text.WordWrap
                        }
                    }
                }
            }
        }
    }

    // 5. Telemetry Log Analysis (Stage 5.5)
    VEGACard {
        objectName: "vegaIntel_logCard"
        Layout.fillWidth: true
        title: qsTr("Telemetry Log Analysis (.tlog)")
        subtitle: qsTr("Offline summary of an existing QGC MAVLink telemetry log — no second recording system")

        RowLayout {
            Layout.fillWidth: true
            spacing: VEGATheme.controlGap

            QGCTextField {
                id: logPathField
                objectName: "vegaIntel_logPathField"
                Layout.fillWidth: true
                Layout.minimumWidth: ScreenTools.defaultFontPixelWidth * 12
                placeholderText: qsTr("Path to a QGC .tlog file")
            }

            QGCButton {
                objectName: "vegaIntel_browseLogBtn"
                text: qsTr("Browse")
                onClicked: logFileDialog.openForLoad()
            }

            QGCButton {
                objectName: "vegaIntel_analyzeBtn"
                text: qsTr("Analyze")
                enabled: root.logAnalyzer !== null && logPathField.text !== ""
                onClicked: {
                    if (root.logAnalyzer) {
                        root.logAnalyzer.analyzeFile(logPathField.text)
                    }
                }
            }
        }

        QGCFileDialog {
            id: logFileDialog
            title: qsTr("Select Telemetry Log")
            nameFilters: [qsTr("Telemetry Logs (*.tlog)"), qsTr("All Files (*)")]
            folder: root.logAnalyzer ? root.logAnalyzer.defaultLogDirectory() : ""

            onAcceptedForLoad: (file) => {
                logPathField.text = file
                if (root.logAnalyzer) {
                    root.logAnalyzer.analyzeFile(file)
                }
                close()
            }
        }

        QGCLabel {
            objectName: "vegaIntel_logError"
            Layout.fillWidth: true
            visible: root.logAnalyzer && root.logAnalyzer.errorString !== ""
            text: root.logAnalyzer ? root.logAnalyzer.errorString : ""
            color: VEGATheme.accent
            font.pointSize: ScreenTools.smallFontPointSize
            wrapMode: Text.WordWrap
        }

        VEGAKeyValueRow {
            objectName: "vegaIntel_logIdentityRow"
            label: qsTr("Log Identity")
            value: root._logAnalyzed
                       ? qsTr("%1 · %2 message(s) · %3 s")
                             .arg(root.logAnalyzer.fileName)
                             .arg(root.logAnalyzer.messageCount)
                             .arg(root.logAnalyzer.durationS)
                       : qsTr("No log analyzed")
            detail: root._logAnalyzed
                        ? qsTr("VEGA ARIES identity: %1 · HEARTBEAT %2 · SYS_STATUS %3 · GPS_RAW_INT %4 · STATUSTEXT %5")
                              .arg(root.logAnalyzer.vegaDetected ? qsTr("confirmed") : qsTr("not confirmed"))
                              .arg(root.logAnalyzer.heartbeatCount)
                              .arg(root.logAnalyzer.sysStatusCount)
                              .arg(root.logAnalyzer.gnssCount)
                              .arg(root.logAnalyzer.statusTextCount)
                        : qsTr("Identity is confirmed only from AUTOPILOT_VERSION flight_custom_version")
            showDivider: true
        }

        VEGAKeyValueRow {
            objectName: "vegaIntel_logTrendRow"
            label: qsTr("Battery, Ground Speed & Altitude Trends")
            value: root._logAnalyzed
                       ? qsTr("Battery %1 · GS %2 · AGL %3")
                             .arg(root.logAnalyzer.batteryMeasured
                                      ? qsTr("%1–%2 V").arg(root.logAnalyzer.batteryMinV.toFixed(2)).arg(root.logAnalyzer.batteryMaxV.toFixed(2))
                                      : qsTr("unavailable"))
                             .arg(root.logAnalyzer.groundSpeedMeasured
                                      ? qsTr("avg %1 / max %2 m/s").arg(root.logAnalyzer.groundSpeedAvgMs.toFixed(2)).arg(root.logAnalyzer.groundSpeedMaxMs.toFixed(2))
                                      : qsTr("unavailable"))
                             .arg(root.logAnalyzer.altitudeMeasured
                                      ? qsTr("%1–%2 m").arg(root.logAnalyzer.altitudeMinM.toFixed(2)).arg(root.logAnalyzer.altitudeMaxM.toFixed(2))
                                      : qsTr("unavailable"))
                       : qsTr("Unavailable")
            detail: qsTr("Statistics are calculated from recorded samples only; missing measurements stay unavailable")
            showDivider: true
        }

        VEGAKeyValueRow {
            objectName: "vegaIntel_logGapRow"
            label: qsTr("Communication Gaps")
            value: root._logAnalyzed
                       ? qsTr("%1 gap(s) · total %2 s · longest %3 s")
                             .arg(root.logAnalyzer.gapCount)
                             .arg((root.logAnalyzer.totalGapMs / 1000).toFixed(1))
                             .arg((root.logAnalyzer.longestGapMs / 1000).toFixed(1))
                       : qsTr("Unavailable")
            detail: root._logAnalyzed && root.logAnalyzer.gnssFixTransitions > 0
                        ? qsTr("%1 GNSS fix transition(s) recorded").arg(root.logAnalyzer.gnssFixTransitions)
                        : qsTr("Gap threshold is applied to recorded message timestamps")
            showDivider: false
        }

        QGCLabel {
            objectName: "vegaIntel_logSummary"
            Layout.fillWidth: true
            text: root.logAnalyzer ? root.logAnalyzer.summaryText : qsTr("No log analyzer")
            color: VEGATheme.textSecondary
            font.pointSize: ScreenTools.smallFontPointSize
            wrapMode: Text.WordWrap
        }

        QGCLabel {
            objectName: "vegaIntel_logLimitation"
            Layout.fillWidth: true
            visible: root.logAnalyzer && root.logAnalyzer.limitationText !== ""
            text: root.logAnalyzer ? qsTr("Limitation: %1").arg(root.logAnalyzer.limitationText) : ""
            color: VEGATheme.textSecondary
            font.pointSize: ScreenTools.smallFontPointSize
            wrapMode: Text.WordWrap
        }
    }
}
