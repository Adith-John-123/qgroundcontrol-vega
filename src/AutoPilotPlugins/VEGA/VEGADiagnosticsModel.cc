#include "VEGADiagnosticsModel.h"

#include <array>

#include "QGCLoggingCategory.h"
#include "VEGATelemetryModel.h"

QGC_LOGGING_CATEGORY(VEGADiagnosticsModelLog, "AutoPilotPlugins.VEGA.VEGADiagnosticsModel")

namespace {

constexpr int kDiagnosticEvaluateIntervalMs = 1000;

const char* const kClassificationFirmware = QT_TRANSLATE_NOOP("VEGADiagnosticsModel", "Firmware reported");
const char* const kClassificationUnavailable = QT_TRANSLATE_NOOP("VEGADiagnosticsModel", "Telemetry unavailable");
const char* const kClassificationInvalid = QT_TRANSLATE_NOOP("VEGADiagnosticsModel", "Measurement invalid");
const char* const kClassificationInspection = QT_TRANSLATE_NOOP("VEGADiagnosticsModel", "Inspection required");
const char* const kClassificationInfo = QT_TRANSLATE_NOOP("VEGADiagnosticsModel", "Informational");

constexpr std::array<const char*, 9> kDiagnosticOrder = {
    "VEGA-TLM-001", "VEGA-TLM-002", "VEGA-GNSS-001", "VEGA-PWR-001", "VEGA-PWR-002",
    "VEGA-SEN-001", "VEGA-SEN-002", "VEGA-FW-001",   "VEGA-FW-002",
};

}  // namespace

VEGADiagnosticsModel::VEGADiagnosticsModel(VEGATelemetryModel* telemetry, QObject* parent)
    : QObject(parent)
    , _telemetry(telemetry)
{
    if (!_telemetry) {
        qCWarning(VEGADiagnosticsModelLog) << "Constructed with null telemetry model";
        return;
    }

    _evaluateTimer.setInterval(kDiagnosticEvaluateIntervalMs);
    connect(&_evaluateTimer, &QTimer::timeout, this, &VEGADiagnosticsModel::_onEvaluateTick);
    _evaluateTimer.start();

    connect(_telemetry, &VEGATelemetryModel::telemetryChanged, this, &VEGADiagnosticsModel::_onEvaluateTick);
    connect(_telemetry, &VEGATelemetryModel::healthLogChanged, this, &VEGADiagnosticsModel::_onHealthLogChanged);
    connect(_telemetry, &VEGATelemetryModel::commandHistoryChanged, this,
            &VEGADiagnosticsModel::_onCommandHistoryChanged);
    connect(_telemetry, &VEGATelemetryModel::missionStatusChanged, this,
            &VEGADiagnosticsModel::_onMissionStatusChanged);
    connect(_telemetry, &VEGATelemetryModel::tlogSettingsChanged, this, &VEGADiagnosticsModel::_onTlogSettingsChanged);

    _evaluate();
}

VEGADiagnosticsModel::~VEGADiagnosticsModel() = default;

QString VEGADiagnosticsModel::severityLabel(Severity severity)
{
    switch (severity) {
        case Severity::Warning:
            return tr("WARNING");
        case Severity::Error:
            return tr("ERROR");
        case Severity::Info:
        default:
            return tr("INFO");
    }
}

int VEGADiagnosticsModel::errorCount() const
{
    int count = 0;
    for (const DiagnosticEntry& entry : _entries) {
        if (entry.severity == Severity::Error) {
            ++count;
        }
    }
    return count;
}

int VEGADiagnosticsModel::warningCount() const
{
    int count = 0;
    for (const DiagnosticEntry& entry : _entries) {
        if (entry.severity == Severity::Warning) {
            ++count;
        }
    }
    return count;
}

int VEGADiagnosticsModel::infoCount() const
{
    int count = 0;
    for (const DiagnosticEntry& entry : _entries) {
        if (entry.severity == Severity::Info) {
            ++count;
        }
    }
    return count;
}

int VEGADiagnosticsModel::overallSeverity() const
{
    int overall = static_cast<int>(Severity::Info);
    for (const DiagnosticEntry& entry : _entries) {
        overall = qMax(overall, static_cast<int>(entry.severity));
    }
    return overall;
}

QString VEGADiagnosticsModel::overallStatusLabel() const
{
    if (!_telemetry || !_telemetry->linkActive()) {
        return tr("Telemetry unavailable");
    }

    switch (static_cast<Severity>(overallSeverity())) {
        case Severity::Error:
            return tr("Error");
        case Severity::Warning:
            return tr("Warning");
        case Severity::Info:
        default:
            return tr("Nominal");
    }
}

QString VEGADiagnosticsModel::overallStatusDetail() const
{
    return tr("%1 diagnostic(s): %2 error, %3 warning, %4 info. Highest severity: %5.")
        .arg(diagnosticCount())
        .arg(errorCount())
        .arg(warningCount())
        .arg(infoCount())
        .arg(severityLabel(static_cast<Severity>(overallSeverity())));
}

void VEGADiagnosticsModel::clearEvents()
{
    if (_events.isEmpty()) {
        return;
    }

    _events.clear();
    _lastHealthLogKey.clear();
    _lastCommandKey.clear();
    emit eventsChanged();
}

void VEGADiagnosticsModel::_onEvaluateTick()
{
    _evaluate();
}

void VEGADiagnosticsModel::_evaluate()
{
    if (!_telemetry) {
        return;
    }

    const bool linkActive = _telemetry->linkActive();

    // 1. Telemetry freshness
    if (!linkActive) {
        _setDiagnostic(QStringLiteral("VEGA-TLM-001"), Severity::Info, tr("Unavailable"),
                       tr("Telemetry unavailable: no active vehicle link."), tr(kClassificationUnavailable));
    } else if (_telemetry->telemetryStale()) {
        _setDiagnostic(QStringLiteral("VEGA-TLM-001"), Severity::Warning, tr("Active"),
                       tr("Telemetry stale: no VEGA stream message received within the freshness window."),
                       tr(kClassificationInspection));
    } else {
        _setDiagnostic(QStringLiteral("VEGA-TLM-001"), Severity::Info, tr("OK"),
                       tr("Telemetry fresh: active VEGA stream within freshness window."), tr(kClassificationInfo));
    }

    // 2. Communication quality
    if (!linkActive || !_telemetry->sysStatusValid()) {
        _setDiagnostic(QStringLiteral("VEGA-TLM-002"), Severity::Info, tr("Unavailable"),
                       tr("Communication statistics unavailable: SYS_STATUS not received."),
                       tr(kClassificationUnavailable));
    } else if ((_telemetry->commDropRatePct() >= 5.0) || (_telemetry->commErrors() > 0)) {
        _setDiagnostic(QStringLiteral("VEGA-TLM-002"), Severity::Warning, tr("Active"),
                       tr("Firmware reports %1 comm error(s) and a %2% drop rate.")
                           .arg(_telemetry->commErrors())
                           .arg(_telemetry->commDropRatePct(), 0, 'f', 2),
                       tr(kClassificationFirmware));
    } else {
        _setDiagnostic(QStringLiteral("VEGA-TLM-002"), Severity::Info, tr("OK"),
                       tr("No firmware-reported communication errors; drop rate %1%.")
                           .arg(_telemetry->commDropRatePct(), 0, 'f', 2),
                       tr(kClassificationFirmware));
    }

    // 3. GNSS fix quality
    if (!linkActive || !_telemetry->gnssTelemetryValid()) {
        _setDiagnostic(QStringLiteral("VEGA-GNSS-001"), Severity::Info, tr("Unavailable"),
                       tr("GNSS telemetry unavailable: GPS_RAW_INT not received."), tr(kClassificationUnavailable));
    } else if (!_telemetry->gnssDetected()) {
        _setDiagnostic(QStringLiteral("VEGA-GNSS-001"), Severity::Warning, tr("No receiver"),
                       tr("No GNSS receiver detected. VEGA requires an external uBlox receiver on UART1."),
                       tr(kClassificationFirmware));
    } else if (!_telemetry->gnssFixValid()) {
        _setDiagnostic(QStringLiteral("VEGA-GNSS-001"), Severity::Warning, tr("No fix"),
                       tr("GNSS receiver detected without a position fix (%1).").arg(_telemetry->gnssFixLabel()),
                       tr(kClassificationInspection));
    } else {
        const QString sats = (_telemetry->gnssSatellites() >= 0)
                                 ? tr("%1 satellite(s)").arg(_telemetry->gnssSatellites())
                                 : tr("satellite count unavailable");
        _setDiagnostic(QStringLiteral("VEGA-GNSS-001"), Severity::Info, tr("OK"),
                       tr("%1 with %2.").arg(_telemetry->gnssFixLabel(), sats), tr(kClassificationInfo));
    }

    // 4. Battery voltage (QGC threshold view over firmware SYS_STATUS voltage)
    const auto powerState = _telemetry->powerHealthState();
    if (!linkActive || (powerState == VEGATelemetryModel::PowerHealthState::Unknown)) {
        _setDiagnostic(QStringLiteral("VEGA-PWR-001"), Severity::Info, tr("Unavailable"),
                       tr("Battery voltage unavailable: awaiting SYS_STATUS power telemetry."),
                       tr(kClassificationUnavailable));
    } else if (powerState == VEGATelemetryModel::PowerHealthState::NotDetected) {
        _setDiagnostic(QStringLiteral("VEGA-PWR-001"), Severity::Info, tr("Invalid"),
                       tr("Battery voltage measurement invalid: SYS_STATUS reports UINT16_MAX or below 0.50 V."),
                       tr(kClassificationInvalid));
    } else if (powerState == VEGATelemetryModel::PowerHealthState::Critical) {
        _setDiagnostic(
            QStringLiteral("VEGA-PWR-001"), Severity::Error, tr("Critical"),
            tr("Battery voltage %1 V is outside the critical window.").arg(_telemetry->batteryVoltageV(), 0, 'f', 2),
            tr(kClassificationInspection));
    } else if (powerState == VEGATelemetryModel::PowerHealthState::Warning) {
        _setDiagnostic(
            QStringLiteral("VEGA-PWR-001"), Severity::Warning, tr("Warning"),
            tr("Battery voltage %1 V is outside the normal window.").arg(_telemetry->batteryVoltageV(), 0, 'f', 2),
            tr(kClassificationInspection));
    } else {
        _setDiagnostic(
            QStringLiteral("VEGA-PWR-001"), Severity::Info, tr("OK"),
            tr("Battery voltage %1 V within the normal window.").arg(_telemetry->batteryVoltageV(), 0, 'f', 2),
            tr(kClassificationInfo));
    }

    // 5. Battery current / state of charge availability
    const bool currentAvailable = _telemetry->batteryCurrentValid();
    const bool percentAvailable = _telemetry->batteryRemainingValid();
    if (currentAvailable || percentAvailable) {
        _setDiagnostic(QStringLiteral("VEGA-PWR-002"), Severity::Info, tr("OK"),
                       tr("Battery measurements available: current %1, state of charge %2.")
                           .arg(currentAvailable ? tr("yes") : tr("no"), percentAvailable ? tr("yes") : tr("no")),
                       tr(kClassificationInfo));
    } else {
        _setDiagnostic(QStringLiteral("VEGA-PWR-002"), Severity::Info, tr("Unavailable"),
                       tr("Battery current and state of charge are not reported by VEGA firmware "
                          "(SYS_STATUS sends -1 / 255)."),
                       tr(kClassificationUnavailable));
    }

    // 6. IMU telemetry
    if (!linkActive) {
        _setDiagnostic(QStringLiteral("VEGA-SEN-001"), Severity::Info, tr("Unavailable"),
                       tr("IMU telemetry unavailable: no active vehicle link."), tr(kClassificationUnavailable));
    } else if (_telemetry->imuTelemetryValid() || _telemetry->scaledImuValid()) {
        _setDiagnostic(QStringLiteral("VEGA-SEN-001"), Severity::Info, tr("OK"),
                       tr("IMU samples received (validity flag set); this is not a calibration result."),
                       tr(kClassificationInfo));
    } else {
        _setDiagnostic(QStringLiteral("VEGA-SEN-001"), Severity::Info, tr("Unavailable"),
                       tr("IMU telemetry unavailable: no HIGHRES_IMU or SCALED_IMU received."),
                       tr(kClassificationUnavailable));
    }

    // 7. Barometer telemetry
    if (!linkActive) {
        _setDiagnostic(QStringLiteral("VEGA-SEN-002"), Severity::Info, tr("Unavailable"),
                       tr("Barometer telemetry unavailable: no active vehicle link."), tr(kClassificationUnavailable));
    } else if (_telemetry->baroTelemetryValid()) {
        _setDiagnostic(QStringLiteral("VEGA-SEN-002"), Severity::Info, tr("OK"),
                       tr("Barometer pressure samples received."), tr(kClassificationInfo));
    } else {
        _setDiagnostic(QStringLiteral("VEGA-SEN-002"), Severity::Info, tr("Unavailable"),
                       tr("Barometer telemetry unavailable: no HIGHRES_IMU barometric fields received."),
                       tr(kClassificationUnavailable));
    }

    // 8. Firmware-reported system health (SYS_HLTH)
    if (!linkActive || !_telemetry->sysHealthValid()) {
        _setDiagnostic(QStringLiteral("VEGA-FW-001"), Severity::Info, tr("Unavailable"),
                       tr("Firmware health metric (SYS_HLTH) not received."), tr(kClassificationUnavailable));
    } else if (_telemetry->sysHealthCode() >= 2) {
        _setDiagnostic(
            QStringLiteral("VEGA-FW-001"), Severity::Error, tr("Critical"),
            tr("Firmware reports a critical health condition (SYS_HLTH %1).").arg(_telemetry->sysHealthLabel()),
            tr(kClassificationFirmware));
    } else if (_telemetry->sysHealthCode() == 1) {
        _setDiagnostic(QStringLiteral("VEGA-FW-001"), Severity::Warning, tr("Warning"),
                       tr("Firmware reports a health warning (SYS_HLTH %1).").arg(_telemetry->sysHealthLabel()),
                       tr(kClassificationFirmware));
    } else {
        _setDiagnostic(QStringLiteral("VEGA-FW-001"), Severity::Info, tr("OK"),
                       tr("Firmware reports normal health (SYS_HLTH %1).").arg(_telemetry->sysHealthLabel()),
                       tr(kClassificationFirmware));
    }

    // 9. Firmware STATUSTEXT messages
    const QVariantList healthLog = _telemetry->healthLog();
    if (healthLog.isEmpty()) {
        _setDiagnostic(QStringLiteral("VEGA-FW-002"), Severity::Info, tr("OK"),
                       tr("No firmware STATUSTEXT messages received in this session."), tr(kClassificationInfo));
    } else {
        const QVariantMap newest = healthLog.first().toMap();
        const bool critical = newest.value(QStringLiteral("isCritical")).toBool();
        const bool warning = newest.value(QStringLiteral("isWarning")).toBool();
        const Severity severity = critical ? Severity::Error : (warning ? Severity::Warning : Severity::Info);
        _setDiagnostic(QStringLiteral("VEGA-FW-002"), severity, tr("Active"),
                       tr("%1: %2").arg(newest.value(QStringLiteral("severityLabel")).toString(),
                                        newest.value(QStringLiteral("text")).toString()),
                       tr(kClassificationFirmware));
    }

    _trackStateTransitions();
    _rebuildVariantList();
}

void VEGADiagnosticsModel::_setDiagnostic(const QString& id, Severity severity, const QString& status,
                                          const QString& description, const QString& classification)
{
    DiagnosticEntry& entry = _entries[id];
    if (entry.id.isEmpty()) {
        entry.id = id;
        if (id.startsWith(QLatin1String("VEGA-TLM"))) {
            entry.category = tr("Telemetry");
        } else if (id.startsWith(QLatin1String("VEGA-GNSS"))) {
            entry.category = tr("GNSS");
        } else if (id.startsWith(QLatin1String("VEGA-PWR"))) {
            entry.category = tr("Power");
        } else if (id.startsWith(QLatin1String("VEGA-SEN"))) {
            entry.category = tr("Sensors");
        } else {
            entry.category = tr("Firmware");
        }
    }

    if ((entry.severity == severity) && (entry.status == status) && (entry.description == description) &&
        (entry.classification == classification)) {
        return;
    }

    entry.severity = severity;
    entry.status = status;
    entry.description = description;
    entry.classification = classification;
    entry.timestamp = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
    _dirty = true;
}

void VEGADiagnosticsModel::_recordEvent(const QString& key, const QString& category, Severity severity,
                                        const QString& description)
{
    if (!key.isEmpty() && (key == _lastEventKey)) {
        return;
    }
    _lastEventKey = key;

    const QDateTime now = QDateTime::currentDateTime();

    QVariantMap entry;
    entry.insert(QStringLiteral("key"), key);
    entry.insert(QStringLiteral("category"), category);
    entry.insert(QStringLiteral("severity"), static_cast<int>(severity));
    entry.insert(QStringLiteral("severityLabel"), severityLabel(severity));
    entry.insert(QStringLiteral("description"), description);
    entry.insert(QStringLiteral("timestamp"), now.toString(QStringLiteral("HH:mm:ss")));
    entry.insert(QStringLiteral("epochMs"), now.toMSecsSinceEpoch());

    _events.append(entry);
    while (_events.size() > MAX_EVENT_ENTRIES) {
        _events.removeFirst();
    }

    emit eventsChanged();
}

void VEGADiagnosticsModel::_trackStateTransitions()
{
    if (!_telemetry) {
        return;
    }

    const bool linkActive = _telemetry->linkActive();
    if (linkActive != _prevLinkActive) {
        _recordEvent(linkActive ? QStringLiteral("link.active") : QStringLiteral("link.inactive"), tr("Link"),
                     Severity::Info, linkActive ? tr("Vehicle link established") : tr("Vehicle link lost"));
        _prevLinkActive = linkActive;

        if (!linkActive) {
            _prevStale = false;
            _prevGnssDetected = false;
            _prevGnssFix = false;
            _prevPowerSeverity = -1;
        }
    }

    if (!linkActive) {
        return;
    }

    const bool stale = _telemetry->telemetryStale();
    if (stale != _prevStale) {
        _recordEvent(stale ? QStringLiteral("telemetry.stale") : QStringLiteral("telemetry.recovered"), tr("Telemetry"),
                     stale ? Severity::Warning : Severity::Info,
                     stale ? tr("Telemetry became stale: no periodic VEGA stream received")
                           : tr("Telemetry recovered: fresh VEGA stream received"));
        _prevStale = stale;
    }

    const bool gnssDetected = _telemetry->gnssDetected();
    if (gnssDetected != _prevGnssDetected) {
        _recordEvent(gnssDetected ? QStringLiteral("gnss.detected") : QStringLiteral("gnss.lost"), tr("GNSS"),
                     Severity::Info,
                     gnssDetected ? tr("GNSS receiver detected") : tr("GNSS receiver no longer detected"));
        _prevGnssDetected = gnssDetected;
    }

    const bool gnssFix = _telemetry->gnssFixValid();
    if (gnssFix != _prevGnssFix) {
        _recordEvent(gnssFix ? QStringLiteral("gnss.fix.acquired") : QStringLiteral("gnss.fix.lost"), tr("GNSS"),
                     gnssFix ? Severity::Info : Severity::Warning,
                     gnssFix ? tr("GNSS position fix acquired (%1)").arg(_telemetry->gnssFixLabel())
                             : tr("GNSS position fix lost (%1)").arg(_telemetry->gnssFixLabel()));
        _prevGnssFix = gnssFix;
    }

    int powerSeverity = -1;
    switch (_telemetry->powerHealthState()) {
        case VEGATelemetryModel::PowerHealthState::Normal:
            powerSeverity = static_cast<int>(Severity::Info);
            break;
        case VEGATelemetryModel::PowerHealthState::Warning:
            powerSeverity = static_cast<int>(Severity::Warning);
            break;
        case VEGATelemetryModel::PowerHealthState::Critical:
            powerSeverity = static_cast<int>(Severity::Error);
            break;
        case VEGATelemetryModel::PowerHealthState::Unknown:
        case VEGATelemetryModel::PowerHealthState::NotDetected:
        default:
            powerSeverity = -1;
            break;
    }

    if (powerSeverity != _prevPowerSeverity) {
        if (powerSeverity >= 0) {
            const auto severity = static_cast<Severity>(powerSeverity);
            QString description;
            if (severity == Severity::Error) {
                description = tr("Battery voltage critical (%1 V)").arg(_telemetry->batteryVoltageV(), 0, 'f', 2);
            } else if (severity == Severity::Warning) {
                description = tr("Battery voltage warning (%1 V)").arg(_telemetry->batteryVoltageV(), 0, 'f', 2);
            } else {
                description = tr("Battery voltage normal (%1 V)").arg(_telemetry->batteryVoltageV(), 0, 'f', 2);
            }
            _recordEvent(QStringLiteral("power.%1").arg(powerSeverity), tr("Power"), severity, description);
        }
        _prevPowerSeverity = powerSeverity;
    }

    const bool recordingActive =
        _telemetry->tlogSaveEnabled() && (_telemetry->tlogSaveNotArmedEnabled() || _telemetry->armed());
    if (!_recordingStateKnown) {
        _recordingStateKnown = true;
        _prevRecordingActive = recordingActive;
    } else if (recordingActive != _prevRecordingActive) {
        _recordEvent(
            recordingActive ? QStringLiteral("tlog.start") : QStringLiteral("tlog.stop"), tr("Logging"), Severity::Info,
            recordingActive ? tr("QGC MAVLink .tlog recording active") : tr("QGC MAVLink .tlog recording inactive"));
        _prevRecordingActive = recordingActive;
    }

    const QString missionStatus = _telemetry->missionSyncStatus();
    if (!missionStatus.isEmpty() && (missionStatus != _prevMissionStatus)) {
        _recordEvent(QStringLiteral("mission.%1").arg(missionStatus), tr("Mission"), Severity::Info,
                     tr("Mission protocol state: %1").arg(missionStatus));
        _prevMissionStatus = missionStatus;
    }
}

void VEGADiagnosticsModel::_onHealthLogChanged()
{
    if (!_telemetry) {
        return;
    }

    const QVariantList healthLog = _telemetry->healthLog();
    if (healthLog.isEmpty()) {
        _lastHealthLogKey.clear();
        _evaluate();
        return;
    }

    const QVariantMap newest = healthLog.first().toMap();
    const QString text = newest.value(QStringLiteral("text")).toString();
    const QString timestamp = newest.value(QStringLiteral("timestamp")).toString();
    const QString key = timestamp + QLatin1Char('|') + text;
    if (key != _lastHealthLogKey) {
        _lastHealthLogKey = key;
        const bool critical = newest.value(QStringLiteral("isCritical")).toBool();
        const bool warning = newest.value(QStringLiteral("isWarning")).toBool();
        _recordEvent(key, tr("Firmware"), critical ? Severity::Error : (warning ? Severity::Warning : Severity::Info),
                     tr("STATUSTEXT [%1]: %2").arg(newest.value(QStringLiteral("severityLabel")).toString(), text));
    }

    _evaluate();
}

void VEGADiagnosticsModel::_onCommandHistoryChanged()
{
    if (!_telemetry) {
        return;
    }

    const QVariantList history = _telemetry->commandHistory();
    if (history.isEmpty()) {
        _lastCommandKey.clear();
        return;
    }

    const QVariantMap newest = history.first().toMap();
    const QString key = newest.value(QStringLiteral("timestamp")).toString() + QLatin1Char('|') +
                        newest.value(QStringLiteral("commandName")).toString() + QLatin1Char('|') +
                        newest.value(QStringLiteral("resultLabel")).toString();
    if (key == _lastCommandKey) {
        return;
    }
    _lastCommandKey = key;

    const bool isError = newest.value(QStringLiteral("isError")).toBool();
    _recordEvent(key, tr("Command"), isError ? Severity::Warning : Severity::Info,
                 tr("%1 result %2")
                     .arg(newest.value(QStringLiteral("commandName")).toString(),
                          newest.value(QStringLiteral("resultLabel")).toString()));
}

void VEGADiagnosticsModel::_onMissionStatusChanged()
{
    _trackStateTransitions();
}

void VEGADiagnosticsModel::_onTlogSettingsChanged()
{
    _trackStateTransitions();
}

void VEGADiagnosticsModel::_rebuildVariantList()
{
    if (!_dirty) {
        return;
    }
    _dirty = false;

    QVariantList next;
    next.reserve(static_cast<qsizetype>(kDiagnosticOrder.size()));
    for (const char* const id : kDiagnosticOrder) {
        const auto it = _entries.constFind(QString::fromLatin1(id));
        if (it == _entries.constEnd()) {
            continue;
        }

        const DiagnosticEntry& entry = it.value();
        QVariantMap item;
        item.insert(QStringLiteral("id"), entry.id);
        item.insert(QStringLiteral("category"), entry.category);
        item.insert(QStringLiteral("severity"), static_cast<int>(entry.severity));
        item.insert(QStringLiteral("severityLabel"), severityLabel(entry.severity));
        item.insert(QStringLiteral("status"), entry.status);
        item.insert(QStringLiteral("description"), entry.description);
        item.insert(QStringLiteral("classification"), entry.classification);
        item.insert(QStringLiteral("timestamp"), entry.timestamp);
        next.append(item);
    }

    if (_diagnostics != next) {
        _diagnostics = next;
        emit diagnosticsChanged();
    }
}
