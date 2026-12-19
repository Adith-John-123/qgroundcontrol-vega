#include "VEGAMotorController.h"

#include <QtCore/QtGlobal>

#include "QGCLoggingCategory.h"
#include "VEGAParameterController.h"
#include "VEGATelemetryModel.h"
#include "Vehicle.h"

QGC_LOGGING_CATEGORY(VEGAMotorControllerLog, "AutoPilotPlugins.VEGA.VEGAMotorController")

namespace {
constexpr int kHardMaxTestPercent = 25;
constexpr int kMinTestSeconds = 1;
constexpr int kMaxTestSeconds = 3;
}  // namespace

VEGAMotorController::VEGAMotorController(Vehicle* vehicle, VEGATelemetryModel* telemetry,
                                         VEGAParameterController* paramController, QObject* parent)
    : QObject(parent)
    , _vehicle(vehicle)
    , _telemetry(telemetry)
    , _paramController(paramController)
{
    if (_vehicle) {
        connect(_vehicle, &Vehicle::armedChanged, this, &VEGAMotorController::_onArmedChanged);
        connect(_vehicle, &Vehicle::mavCommandResult, this, &VEGAMotorController::_onMavCommandResult);
    }

    if (_telemetry) {
        _lastLinkActive = _telemetry->linkActive();
        connect(_telemetry, &VEGATelemetryModel::telemetryChanged, this, &VEGAMotorController::_onTelemetryChanged);
    }

    if (_paramController) {
        connect(_paramController, &VEGAParameterController::stateChanged, this, &VEGAMotorController::_onParamsChanged);
        for (const char* key : {"MOTOR_ENABLE", "PWM_OPERATIONAL", "MOT_TEST_MAX_PCT"}) {
            if (VEGAParameterEntry* const entry = _paramController->entryForName(QLatin1String(key))) {
                connect(entry, &VEGAParameterEntry::entryChanged, this, &VEGAMotorController::_onParamsChanged);
            }
        }
    }

    qCDebug(VEGAMotorControllerLog) << this;
}

VEGAMotorController::~VEGAMotorController() = default;

bool VEGAMotorController::motorEnable() const
{
    if (!_paramController) {
        return false;
    }
    const VEGAParameterEntry* const entry = _paramController->entryForName(QStringLiteral("MOTOR_ENABLE"));
    return entry && entry->presentOnVehicle() && (entry->confirmedValue() != 0);
}

bool VEGAMotorController::pwmOperational() const
{
    if (!_paramController) {
        return false;
    }
    const VEGAParameterEntry* const entry = _paramController->entryForName(QStringLiteral("PWM_OPERATIONAL"));
    return entry && entry->presentOnVehicle() && (entry->confirmedValue() != 0);
}

int VEGAMotorController::maxTestPercent() const
{
    if (!_paramController) {
        return 20;
    }
    const VEGAParameterEntry* const entry = _paramController->entryForName(QStringLiteral("MOT_TEST_MAX_PCT"));
    if (!entry || !entry->presentOnVehicle()) {
        return 20;
    }
    return qBound(1, entry->confirmedValue(), kHardMaxTestPercent);
}

bool VEGAMotorController::armed() const
{
    const bool vehicleArmed = _vehicle && _vehicle->armed();
    const bool telemetryArmed = _telemetry && _telemetry->armed();
    return vehicleArmed || telemetryArmed;
}

bool VEGAMotorController::linkActive() const
{
    return _telemetry && _telemetry->linkActive() && !_telemetry->telemetryStale();
}

bool VEGAMotorController::canTestMotors() const
{
    return linkActive() && _propConfirmed && !armed() && pwmOperational() && motorEnable();
}

void VEGAMotorController::setPropConfirmed(bool confirmed)
{
    if (confirmed && armed()) {
        _resetConfirmation(tr("Propeller confirmation blocked while vehicle is armed."));
        return;
    }
    if (_propConfirmed == confirmed) {
        return;
    }
    _propConfirmed = confirmed;
    _statusMessage = _propConfirmed ? tr("Propellers-off safety lock cleared for this Motors session.")
                                    : tr("Propellers-off safety lock engaged.");
    emit stateChanged();
}

void VEGAMotorController::setTestPercent(int percent)
{
    const int clamped = qBound(1, percent, maxTestPercent());
    if (_testPercent == clamped) {
        return;
    }
    _testPercent = clamped;
    emit stateChanged();
}

void VEGAMotorController::setTestSeconds(int seconds)
{
    const int clamped = qBound(kMinTestSeconds, seconds, kMaxTestSeconds);
    if (_testSeconds == clamped) {
        return;
    }
    _testSeconds = clamped;
    emit stateChanged();
}

void VEGAMotorController::onPageActivated()
{
    // Intentionally leave _propConfirmed untouched unless invalidated; always start fresh after exit.
    emit stateChanged();
}

void VEGAMotorController::onPageDeactivated()
{
    _resetConfirmation(tr("Propellers-off confirmation reset on leaving Motors page."));
}

bool VEGAMotorController::runMotorTest(int motorIndex1To4)
{
    if ((motorIndex1To4 < 1) || (motorIndex1To4 > 4)) {
        _statusMessage = tr("Invalid motor index %1 (expected M1..M4).").arg(motorIndex1To4);
        emit stateChanged();
        return false;
    }
    return _dispatchMotorTestCommand(
        motorIndex1To4, qBound(1, _testPercent, maxTestPercent()),
        qBound(kMinTestSeconds, _testSeconds, kMaxTestSeconds), 1, MOTOR_TEST_ORDER_BOARD,
        tr("Motor %1 test (%2% for %3 s)").arg(motorIndex1To4).arg(_testPercent).arg(_testSeconds));
}

bool VEGAMotorController::runSequenceTest()
{
    return _dispatchMotorTestCommand(
        1, qBound(1, _testPercent, maxTestPercent()), qBound(kMinTestSeconds, _testSeconds, kMaxTestSeconds), 4,
        MOTOR_TEST_ORDER_SEQUENCE, tr("Sequence test M1–M4 (%1% · %2 s/motor)").arg(_testPercent).arg(_testSeconds));
}

void VEGAMotorController::stopAllMotors()
{
    if (!_vehicle || !linkActive()) {
        _statusMessage = tr("Cannot stop motors: MAVLink link inactive.");
        emit stateChanged();
        return;
    }

    _testInProgress = false;
    _statusMessage = tr("Sending emergency motor test stop...");
    emit stateChanged();

    _vehicle->sendMavCommand(_vehicle->defaultComponentId(), MAV_CMD_DO_MOTOR_TEST, true, 0.0f,
                             static_cast<float>(MOTOR_TEST_THROTTLE_PERCENT), 0.0f, 0.0f, 0.0f,
                             static_cast<float>(MOTOR_TEST_ORDER_BOARD), 0.0f);
}

bool VEGAMotorController::_dispatchMotorTestCommand(int motor, int percent, int seconds, int motorCount, int order,
                                                    const QString& label)
{
    if (!canTestMotors() || !_vehicle) {
        _statusMessage =
            tr("Motor test blocked: confirm propellers removed, disarm vehicle, and enable MOTOR_ENABLE = 1.");
        emit stateChanged();
        return false;
    }

    _testInProgress = true;
    _statusMessage = tr("Commanding %1...").arg(label);
    emit stateChanged();

    _vehicle->sendMavCommand(_vehicle->defaultComponentId(), MAV_CMD_DO_MOTOR_TEST, true, static_cast<float>(motor),
                             static_cast<float>(MOTOR_TEST_THROTTLE_PERCENT), static_cast<float>(percent),
                             static_cast<float>(seconds), static_cast<float>(motorCount), static_cast<float>(order),
                             0.0f);
    return true;
}

void VEGAMotorController::_resetConfirmation(const QString& reason)
{
    const bool changed = _propConfirmed || _testInProgress || (!reason.isEmpty() && (_statusMessage != reason));
    _propConfirmed = false;
    _testInProgress = false;
    if (!reason.isEmpty()) {
        _statusMessage = reason;
    }
    if (changed) {
        emit stateChanged();
    }
}

void VEGAMotorController::_onTelemetryChanged()
{
    const bool currentLink = linkActive();
    if (_lastLinkActive != currentLink) {
        _lastLinkActive = currentLink;
        _resetConfirmation(currentLink ? tr("MAVLink reconnected — reconfirm propellers removed before testing.")
                                       : tr("MAVLink link lost — propellers-off confirmation cleared."));
        return;
    }

    if (armed() && _propConfirmed) {
        _resetConfirmation(tr("Vehicle armed — propellers-off confirmation automatically reset."));
        return;
    }

    emit stateChanged();
}

void VEGAMotorController::_onArmedChanged(bool nextArmed)
{
    if (nextArmed) {
        _resetConfirmation(tr("Vehicle armed — motor test safety confirmation reset."));
    } else {
        emit stateChanged();
    }
}

void VEGAMotorController::_onParamsChanged()
{
    const int maxPct = maxTestPercent();
    if (_testPercent > maxPct) {
        _testPercent = maxPct;
    }
    emit stateChanged();
}

void VEGAMotorController::_onMavCommandResult(quint32 vehicleId, int targetComponent, int command, int ackResult,
                                              int failureCode)
{
    Q_UNUSED(targetComponent);
    if (!_vehicle || (vehicleId != static_cast<quint32>(_vehicle->id())) || (command != MAV_CMD_DO_MOTOR_TEST)) {
        return;
    }

    _testInProgress = false;
    if (failureCode != VehicleTypes::MavCmdResultCommandResultOnly) {
        _statusMessage = tr("Motor test command timed out or failed before ACK.");
    } else if (ackResult == MAV_RESULT_ACCEPTED) {
        _statusMessage = tr("Motor test command accepted by autopilot.");
    } else {
        _statusMessage =
            tr("Motor test rejected (%1).").arg(QGCMAVLink::mavResultToString(static_cast<MAV_RESULT>(ackResult)));
    }
    emit stateChanged();
}
