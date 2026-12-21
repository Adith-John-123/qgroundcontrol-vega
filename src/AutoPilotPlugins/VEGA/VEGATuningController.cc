#include "VEGATuningController.h"

#include <QtCore/QtGlobal>

#include "QGCLoggingCategory.h"
#include "VEGAParameterController.h"
#include "VEGATelemetryModel.h"
#include "Vehicle.h"

QGC_LOGGING_CATEGORY(VEGATuningControllerLog, "AutoPilotPlugins.VEGA.VEGATuningController")

namespace {
constexpr int32_t kTuningStreamIntervalUs = 50000;  // 20 Hz within firmware 50..100 ms window
constexpr int32_t kTuningStreamDisableUs = -1;
}  // namespace

VEGATuningController::VEGATuningController(Vehicle* vehicle, VEGATelemetryModel* telemetry,
                                           VEGAParameterController* paramController, QObject* parent)
    : QObject(parent)
    , _vehicle(vehicle)
    , _telemetry(telemetry)
    , _paramController(paramController)
{
    if (_vehicle) {
        connect(_vehicle, &Vehicle::mavCommandResult, this, &VEGATuningController::_onMavCommandResult);
    }
    if (_telemetry) {
        connect(_telemetry, &VEGATelemetryModel::rateSampleArrived, this, &VEGATuningController::_onRateSampleArrived);
        connect(_telemetry, &VEGATelemetryModel::telemetryChanged, this, &VEGATuningController::_onTelemetryChanged);
    }
    if (_paramController) {
        connect(_paramController, &VEGAParameterController::stateChanged, this,
                &VEGATuningController::_onParamsChanged);
        if (VEGAParameterEntry* const pidEntry = _paramController->entryForName(QStringLiteral("PID_SUPPORTED"))) {
            connect(pidEntry, &VEGAParameterEntry::entryChanged, this, &VEGATuningController::_onParamsChanged);
        }
    }

    qCDebug(VEGATuningControllerLog) << this;
}

VEGATuningController::~VEGATuningController()
{
    if (_streamRequested) {
        _sendStreamIntervalCommand(kTuningStreamDisableUs);
    }
}

bool VEGATuningController::pidSupported() const
{
    if (!_paramController) {
        return false;
    }
    const VEGAParameterEntry* const entry = _paramController->entryForName(QStringLiteral("PID_SUPPORTED"));
    return entry && entry->presentOnVehicle() && (entry->confirmedValue() != 0);
}

bool VEGATuningController::setpointActive() const
{
    return _telemetry && _telemetry->linkActive() && !_telemetry->telemetryStale() && _telemetry->attitudeTargetValid();
}

QString VEGATuningController::streamStatusLabel() const
{
    if (!_telemetry || !_telemetry->linkActive()) {
        return tr("Link inactive");
    }
    if (!_streamSupported) {
        return tr("Setpoint stream unsupported by firmware (plotting measured rates only)");
    }
    if (setpointActive()) {
        return tr("Live Setpoint vs Measured stream active (ATTITUDE + ATTITUDE_TARGET)");
    }
    if (_streamRequested) {
        return tr("Requested ATTITUDE_TARGET (20 Hz); awaiting setpoint packets...");
    }
    return tr("On-demand tuning stream idle");
}

QVariantList VEGATuningController::plotPoints() const
{
    QVariantList result;
    result.reserve(static_cast<qsizetype>(_samples.size()));
    for (const RateSample& sample : _samples) {
        double sp = sample.spRoll;
        double meas = sample.measRoll;
        if (_activeAxis == 1) {
            sp = sample.spPitch;
            meas = sample.measPitch;
        } else if (_activeAxis == 2) {
            sp = sample.spYaw;
            meas = sample.measYaw;
        }
        result.append(QVariantMap{
            {QStringLiteral("seq"), static_cast<qulonglong>(sample.seq)},
            {QStringLiteral("sp"), sp},
            {QStringLiteral("meas"), meas},
            {QStringLiteral("hasSetpoint"), sample.hasSetpoint},
        });
    }
    return result;
}

QString VEGATuningController::lastUndoDescription() const
{
    if (_undoStack.isEmpty()) {
        return tr("Nothing to undo");
    }
    const UndoItem& top = _undoStack.last();
    return tr("%1: %2 to %3").arg(top.name).arg(top.appliedValue).arg(top.previousValue);
}

void VEGATuningController::setActiveAxis(int axis)
{
    const int clamped = qBound(0, axis, 2);
    if (_activeAxis == clamped) {
        return;
    }
    _activeAxis = clamped;
    emit plotChanged();
}

void VEGATuningController::onPageActivated()
{
    _pageActive = true;
    _streamSupported = true;
    if (_vehicle && _telemetry && _telemetry->linkActive()) {
        _streamRequested = true;
        _sendStreamIntervalCommand(kTuningStreamIntervalUs);
    }
    emit stateChanged();
}

void VEGATuningController::onPageDeactivated()
{
    _pageActive = false;
    if (_streamRequested) {
        _streamRequested = false;
        _sendStreamIntervalCommand(kTuningStreamDisableUs);
    }
    emit stateChanged();
}

bool VEGATuningController::commitParameter(const QString& name, int value)
{
    if (!_paramController || !pidSupported()) {
        _statusMessage = tr("Tuning write rejected: PID_SUPPORTED is 0 or parameter controller unavailable.");
        emit stateChanged();
        return false;
    }

    const VEGAParameterEntry* const entry = _paramController->entryForName(name);
    if (!entry || !entry->presentOnVehicle() || entry->readOnly()) {
        _statusMessage = tr("Parameter %1 is missing or read-only.").arg(name);
        emit stateChanged();
        return false;
    }

    const int clamped = qBound(entry->minValue(), value, entry->maxValue());
    const int prevVal = entry->confirmedValue();
    if (clamped == prevVal) {
        _statusMessage = tr("%1 is already confirmed at %2.").arg(name).arg(clamped);
        emit stateChanged();
        return true;
    }

    if (!_paramController->applyParameterValue(name, QString::number(clamped))) {
        _statusMessage = tr("Failed to queue %1 = %2.").arg(name).arg(clamped);
        emit stateChanged();
        return false;
    }

    _undoStack.append(UndoItem{name, prevVal, clamped});
    constexpr int kMaxUndoEntries = 32;
    while (_undoStack.size() > kMaxUndoEntries) {
        _undoStack.removeFirst();
    }
    _statusMessage = tr("Committed %1 = %2 (was %3).").arg(name).arg(clamped).arg(prevVal);
    emit stateChanged();
    return true;
}

bool VEGATuningController::undoLastTune()
{
    if (!_paramController || _undoStack.isEmpty()) {
        return false;
    }

    const UndoItem top = _undoStack.last();
    if (!_paramController->applyParameterValue(top.name, QString::number(top.previousValue))) {
        _statusMessage = tr("Failed to revert %1 to %2.").arg(top.name).arg(top.previousValue);
        emit stateChanged();
        return false;
    }

    _undoStack.removeLast();
    _statusMessage = tr("Reverted %1 back to %2.").arg(top.name).arg(top.previousValue);
    emit stateChanged();
    return true;
}

void VEGATuningController::clearPlot()
{
    _samples.clear();
    emit plotChanged();
}

void VEGATuningController::_sendStreamIntervalCommand(int32_t intervalUs)
{
    if (!_vehicle || !_telemetry || !_telemetry->linkActive()) {
        return;
    }

    _vehicle->sendMavCommand(_vehicle->defaultComponentId(), MAV_CMD_SET_MESSAGE_INTERVAL, false,
                             static_cast<float>(MAVLINK_MSG_ID_ATTITUDE_TARGET), static_cast<float>(intervalUs), 0.0f,
                             0.0f, 0.0f, 0.0f, 0.0f);
}

void VEGATuningController::_onRateSampleArrived()
{
    if (!_telemetry || !_telemetry->linkActive()) {
        return;
    }

    RateSample sample;
    sample.seq = _nextSeq++;
    sample.measRoll = _telemetry->rollRateDegS();
    sample.measPitch = _telemetry->pitchRateDegS();
    sample.measYaw = _telemetry->yawRateDegS();
    sample.hasSetpoint = _telemetry->attitudeTargetValid();
    if (sample.hasSetpoint) {
        sample.spRoll = _telemetry->rateSetpointRollDegS();
        sample.spPitch = _telemetry->rateSetpointPitchDegS();
        sample.spYaw = _telemetry->rateSetpointYawDegS();
    }

    _samples.push_back(sample);
    while (_samples.size() > MAX_PLOT_POINTS) {
        _samples.pop_front();
    }

    emit plotChanged();
    emit stateChanged();
}

void VEGATuningController::_onTelemetryChanged()
{
    if (!_telemetry) {
        return;
    }
    if (!_telemetry->linkActive() && _streamRequested) {
        _streamRequested = false;
    }
    emit stateChanged();
}

void VEGATuningController::_onParamsChanged()
{
    emit stateChanged();
}

void VEGATuningController::_onMavCommandResult(quint32 vehicleId, int targetComponent, int command, int ackResult,
                                               int failureCode)
{
    Q_UNUSED(targetComponent);
    if (!_vehicle || (vehicleId != static_cast<quint32>(_vehicle->id())) || (command != MAV_CMD_SET_MESSAGE_INTERVAL)) {
        return;
    }

    if ((failureCode == VehicleTypes::MavCmdResultCommandResultOnly) &&
        ((ackResult == MAV_RESULT_UNSUPPORTED) || (ackResult == MAV_RESULT_DENIED))) {
        _streamSupported = false;
        _streamRequested = false;
        emit stateChanged();
    } else if ((failureCode == VehicleTypes::MavCmdResultCommandResultOnly) && (ackResult == MAV_RESULT_ACCEPTED) &&
               _pageActive) {
        _streamSupported = true;
        emit stateChanged();
    }
}
