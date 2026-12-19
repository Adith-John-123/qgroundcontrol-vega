#include "VEGACalibrationController.h"

#include <algorithm>
#include <array>
#include <cmath>

#include <QtCore/QSet>
#include <QtCore/QVariantMap>

#include "LinkInterface.h"
#include "MAVLinkLib.h"
#include "MAVLinkProtocol.h"
#include "QGCLoggingCategory.h"
#include "VEGAParameterController.h"
#include "VEGATelemetryModel.h"
#include "Vehicle.h"
#include "VehicleLinkManager.h"

Q_LOGGING_CATEGORY(VEGACalibrationControllerLog, "AutoPilotPlugins.VEGA.VEGACalibrationController")

namespace {

constexpr double kStillnessGyroLimitRadS = 0.08;
constexpr int kMinRadioSpanUs = 400;
constexpr int kAdcFsMinMv = 3300;
constexpr int kAdcFsMaxMv = 33000;

constexpr std::array<const char*, 6> kAccelStepLabels = {
    "Step 1/6: Place vehicle LEVEL on flat surface and hold still",
    "Step 2/6: Place vehicle on LEFT side and hold still",
    "Step 3/6: Place vehicle on RIGHT side and hold still",
    "Step 4/6: Point vehicle NOSE DOWN and hold still",
    "Step 5/6: Point vehicle NOSE UP and hold still",
    "Step 6/6: Place vehicle UPSIDE DOWN and hold still",
};

}  // namespace

VEGACalibrationController::VEGACalibrationController(Vehicle* vehicle, VEGATelemetryModel* telemetry,
                                                     VEGAParameterController* paramController, QObject* parent)
    : QObject(parent)
    , _vehicle(vehicle)
    , _telemetry(telemetry)
    , _paramController(paramController)
{
    if (!_vehicle) {
        qCWarning(VEGACalibrationControllerLog) << "Constructed with null Vehicle";
        return;
    }

    connect(_vehicle, &Vehicle::mavlinkMessageReceived, this, &VEGACalibrationController::_onMavlinkMessageReceived);
    connect(_vehicle, &Vehicle::armedChanged, this, &VEGACalibrationController::_onArmedChanged);
    if (VehicleLinkManager* const linkMgr = _vehicle->vehicleLinkManager()) {
        connect(linkMgr, &VehicleLinkManager::communicationLostChanged, this,
                &VEGACalibrationController::_onLinkChanged);
        connect(linkMgr, &VehicleLinkManager::primaryLinkChanged, this, &VEGACalibrationController::_onLinkChanged);
    }

    if (_telemetry) {
        connect(_telemetry, &VEGATelemetryModel::telemetryChanged, this,
                &VEGACalibrationController::_onTelemetryChanged);
    }
    if (_paramController) {
        connect(_paramController, &VEGAParameterController::stateChanged, this,
                &VEGACalibrationController::liveStateChanged);
    }
}

VEGACalibrationController::~VEGACalibrationController() = default;

QVariantList VEGACalibrationController::accelStepsDone() const
{
    QVariantList out;
    out.reserve(6);
    for (const bool done : _accelStepsDone) {
        out.append(done);
    }
    return out;
}

bool VEGACalibrationController::canStart() const
{
    if (!_vehicle || !_isLinkConnected() || _vehicle->armed() || _active) {
        return false;
    }
    if (_telemetry && _telemetry->telemetryStale()) {
        return false;
    }
    return true;
}

QVariantList VEGACalibrationController::radioMinUs() const
{
    QVariantList out;
    for (const int val : _radioMinUs) {
        out.append(val);
    }
    return out;
}

QVariantList VEGACalibrationController::radioMaxUs() const
{
    QVariantList out;
    for (const int val : _radioMaxUs) {
        out.append(val);
    }
    return out;
}

QVariantList VEGACalibrationController::radioTrimUs() const
{
    QVariantList out;
    for (const int val : _radioTrimUs) {
        out.append(val);
    }
    return out;
}

bool VEGACalibrationController::radioRangeValid() const
{
    for (size_t i = 0; i < 4; ++i) {
        const int minUs = _radioMinUs[i];
        const int trimUs = _radioTrimUs[i];
        const int maxUs = _radioMaxUs[i];
        if ((minUs >= trimUs) || (trimUs >= maxUs) || ((maxUs - minUs) < kMinRadioSpanUs)) {
            return false;
        }
    }
    return true;
}

bool VEGACalibrationController::rcMapUnique() const
{
    if (!_paramController) {
        return true;
    }

    static constexpr std::array<const char*, 4> kAxisParams = {
        "RC_MAP_ROLL",
        "RC_MAP_PITCH",
        "RC_MAP_THROTTLE",
        "RC_MAP_YAW",
    };
    QSet<int> usedChannels;
    for (const char* name : kAxisParams) {
        const VEGAParameterEntry* const entry = _paramController->entryForName(QString::fromLatin1(name));
        if (!entry || !entry->presentOnVehicle()) {
            continue;
        }
        const int ch = entry->confirmedValue();
        if (ch <= 0) {
            return false;
        }
        if (usedChannels.contains(ch)) {
            return false;
        }
        usedChannels.insert(ch);
    }
    return true;
}

bool VEGACalibrationController::startGyroCalibration()
{
    if (!_beginPreflightGuard(tr("Gyroscope calibration"))) {
        return false;
    }

    _active = true;
    _calType = CalGyro;
    _phaseState = Running;
    _progressPct = 15;
    _statusText = tr("Starting gyroscope calibration...");
    _instructionText = tr("Hold the vehicle completely still until calibration finishes.");
    _errorText.clear();
    emit stateChanged();
    emit liveStateChanged();

    return _sendPreflightCalCommand(1.0f, 0.0f, 0.0f, 0.0f, 0.0f);
}

bool VEGACalibrationController::startBaroCalibration()
{
    if (!_beginPreflightGuard(tr("Barometer zeroing"))) {
        return false;
    }

    _active = true;
    _calType = CalBaro;
    _phaseState = Running;
    _progressPct = 20;
    _statusText = tr("Zeroing ground barometer baseline...");
    _instructionText = tr("Keep the vehicle on the ground away from prop wash.");
    _errorText.clear();
    emit stateChanged();
    emit liveStateChanged();

    return _sendPreflightCalCommand(0.0f, 0.0f, 1.0f, 0.0f, 0.0f);
}

bool VEGACalibrationController::startAccelCalibration()
{
    if (!_beginPreflightGuard(tr("6-position accelerometer calibration"))) {
        return false;
    }

    _active = true;
    _calType = CalAccel;
    _phaseState = Running;
    _progressPct = 10;
    _accelStep = 0;
    _pendingAccelPos = 0;
    _accelStepsDone.fill(false);
    _statusText = tr("Requesting 6-position accelerometer calibration...");
    _instructionText = QString::fromLatin1(kAccelStepLabels[0]);
    _errorText.clear();
    emit stateChanged();
    emit liveStateChanged();

    return _sendPreflightCalCommand(0.0f, 0.0f, 0.0f, 0.0f, 1.0f);
}

bool VEGACalibrationController::confirmAccelPosition()
{
    if (!_active || (_calType != CalAccel) || !_vehicle || !_isLinkConnected() || _vehicle->armed()) {
        return false;
    }
    if ((_accelStep < 0) || (_accelStep >= 6)) {
        return false;
    }

    const int nextPosParam = _accelStep + 1;
    _pendingAccelPos = nextPosParam;
    _statusText = tr("Capturing orientation %1/6...").arg(nextPosParam);
    emit stateChanged();
    _vehicle->sendMavCommand(_vehicle->defaultComponentId(), MAV_CMD_ACCELCAL_VEHICLE_POS, false,
                             static_cast<float>(nextPosParam));
    return true;
}

bool VEGACalibrationController::startLevelHorizon()
{
    if (!_beginPreflightGuard(tr("Level horizon trim"))) {
        return false;
    }

    _active = true;
    _calType = CalLevel;
    _phaseState = Running;
    _progressPct = 50;
    _statusText = tr("Capturing level horizon trim...");
    _instructionText = tr("Ensure the airframe sits on a level surface.");
    _errorText.clear();
    emit stateChanged();
    emit liveStateChanged();

    return _sendPreflightCalCommand(0.0f, 0.0f, 0.0f, 0.0f, 2.0f);
}

bool VEGACalibrationController::startRadioCalibration()
{
    if (!_beginPreflightGuard(tr("Radio stick calibration"))) {
        return false;
    }

    _active = true;
    _calType = CalRadio;
    _phaseState = Running;
    _progressPct = 10;
    _radioMinUs = {2200, 2200, 2200, 2200};
    _radioMaxUs = {800, 800, 800, 800};
    _radioTrimUs = {1500, 1500, 1500, 1500};
    _statusText = tr("RC calibration active (PREARM_MSK CALIB latched).");
    _instructionText = tr("Move Roll, Pitch, Throttle, and Yaw sticks to all extremes, then center sticks and Save.");
    _errorText.clear();
    _sampleRadioChannels();
    emit radioCaptureChanged();
    emit stateChanged();
    emit liveStateChanged();

    return _sendPreflightCalCommand(0.0f, 0.0f, 0.0f, 1.0f, 0.0f);
}

bool VEGACalibrationController::captureRadioTrimAndFinish()
{
    if (!_active || (_calType != CalRadio) || !_vehicle || !_paramController) {
        return false;
    }
    if (!rcMapUnique()) {
        _errorText =
            tr("Primary RC axis assignments (RC_MAP_ROLL/PITCH/THROTTLE/YAW) must be unique non-zero channels.");
        emit stateChanged();
        return false;
    }
    if (!radioRangeValid()) {
        _errorText =
            tr("Every primary channel CH1..CH4 must span at least %1 us with MIN < TRIM < MAX.").arg(kMinRadioSpanUs);
        emit stateChanged();
        return false;
    }

    QVariantMap updates;
    for (int i = 0; i < 4; ++i) {
        const QString prefix = QStringLiteral("RC%1_").arg(i + 1);
        updates.insert(prefix + QStringLiteral("MIN"), _radioMinUs[static_cast<size_t>(i)]);
        updates.insert(prefix + QStringLiteral("MAX"), _radioMaxUs[static_cast<size_t>(i)]);
        updates.insert(prefix + QStringLiteral("TRIM"), _radioTrimUs[static_cast<size_t>(i)]);
    }

    if (!_paramController->applyParameterBatch(updates)) {
        _errorText = _paramController->lastBannerMessage();
        emit stateChanged();
        return false;
    }

    (void) _sendPreflightCalCommand(0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    _finishWithState(Completed, tr("Radio stick min/max/trim ranges saved to firmware RAM."), QString(), false);
    return true;
}

void VEGACalibrationController::cancelCalibration()
{
    if (!_active) {
        return;
    }

    if (_vehicle && _isLinkConnected()) {
        if (SharedLinkInterfacePtr sharedLink = _vehicle->vehicleLinkManager()->primaryLink().lock()) {
            mavlink_message_t cancelMsg{};
            (void) mavlink_msg_command_cancel_pack_chan(
                MAVLinkProtocol::instance()->getSystemId(), MAVLinkProtocol::getComponentId(),
                sharedLink->mavlinkChannel(), &cancelMsg, static_cast<uint8_t>(_vehicle->id()),
                static_cast<uint8_t>(_vehicle->defaultComponentId()), MAV_CMD_PREFLIGHT_CALIBRATION);
            (void) _vehicle->sendMessageOnLinkThreadSafe(sharedLink.get(), cancelMsg);
        }
        if (_calType == CalRadio) {
            (void) _sendPreflightCalCommand(0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
        }
    }

    _finishWithState(Cancelled, tr("Calibration cancelled."), QString(), false);
    _staleCancelAckPending = true;
}

int VEGACalibrationController::previewVoltageDividerFullScaleMv(double measuredVoltageV) const
{
    if (!_telemetry || !_paramController || !std::isfinite(measuredVoltageV) || (measuredVoltageV <= 0.1)) {
        return -1;
    }

    const double reportedV = _telemetry->batteryVoltageV();
    if (!_telemetry->batteryVoltageValid() || !std::isfinite(reportedV) || (reportedV <= 0.1)) {
        return -1;
    }

    const VEGAParameterEntry* const adcFsEntry = _paramController->entryForName(QStringLiteral("BATT_ADC_FS_MV"));
    if (!adcFsEntry || !adcFsEntry->presentOnVehicle()) {
        return -1;
    }

    const double scaled = static_cast<double>(adcFsEntry->confirmedValue()) * (measuredVoltageV / reportedV);
    if (!std::isfinite(scaled)) {
        return -1;
    }

    return static_cast<int>(std::clamp<long>(std::lround(scaled), kAdcFsMinMv, kAdcFsMaxMv));
}

bool VEGACalibrationController::applyVoltageDividerTrim(double measuredVoltageV)
{
    if (!_paramController || !_vehicle || _vehicle->armed()) {
        return false;
    }

    const int nextFsMv = previewVoltageDividerFullScaleMv(measuredVoltageV);
    if (nextFsMv < kAdcFsMinMv) {
        return false;
    }

    return _paramController->applyParameterValue(QStringLiteral("BATT_ADC_FS_MV"), QString::number(nextFsMv));
}

void VEGACalibrationController::_onMavlinkMessageReceived(const mavlink_message_t& message)
{
    if (!_vehicle || (message.sysid != _vehicle->id()) || (message.compid != _vehicle->defaultComponentId())) {
        return;
    }

    if (message.msgid == MAVLINK_MSG_ID_COMMAND_ACK) {
        mavlink_command_ack_t ack{};
        mavlink_msg_command_ack_decode(&message, &ack);

        if ((ack.command == MAV_CMD_ACCELCAL_VEHICLE_POS) && _active && (_calType == CalAccel)) {
            if (ack.result == MAV_RESULT_ACCEPTED) {
                const int targetStep = (_pendingAccelPos > 0) ? std::clamp(std::max(_accelStep, _pendingAccelPos), 0, 6)
                                                              : std::min(_accelStep + 1, 6);
                for (int s = 0; s < targetStep; ++s) {
                    _accelStepsDone[static_cast<size_t>(s)] = true;
                }
                _accelStep = targetStep;
                _pendingAccelPos = 0;
                _progressPct = std::min(95, 10 + (_accelStep * 14));
                if (_accelStep < 6) {
                    _statusText = tr("Orientation %1/6 captured.").arg(_accelStep);
                    _instructionText = QString::fromLatin1(kAccelStepLabels[static_cast<size_t>(_accelStep)]);
                } else {
                    _statusText = tr("Fitting 6-position accelerometer offsets and scale...");
                }
                emit stateChanged();
            } else {
                _finishWithState(Failed, tr("Position capture rejected."),
                                 tr("Firmware rejected position step (%1).").arg(ack.result));
            }
            return;
        }

        if ((ack.command == MAV_CMD_PREFLIGHT_CALIBRATION) && _active) {
            if (_calType == CalRadio) {
                if ((ack.result != MAV_RESULT_ACCEPTED) && (ack.result != MAV_RESULT_CANCELLED)) {
                    _finishWithState(Failed, tr("Radio calibration rejected."),
                                     tr("Firmware rejected RC calibration lock (%1).").arg(ack.result));
                }
                return;
            }

            if ((ack.result != MAV_RESULT_CANCELLED) && _staleCancelAckPending) {
                _staleCancelAckPending = false;
            }
            switch (ack.result) {
                case MAV_RESULT_IN_PROGRESS:
                    _phaseState = (_calType == CalAccel) ? WaitingForStep : Running;
                    _statusText = (_calType == CalAccel) ? tr("Awaiting vehicle orientation 1/6...")
                                                         : tr("Calibration running on firmware...");
                    emit stateChanged();
                    break;
                case MAV_RESULT_ACCEPTED:
                    if (_calType == CalAccel) {
                        _accelStepsDone.fill(true);
                        _accelStep = 6;
                    }
                    _finishWithState(Completed, tr("Calibration succeeded; refreshing parameters..."), QString(), true);
                    break;
                case MAV_RESULT_CANCELLED:
                    if (_staleCancelAckPending) {
                        _staleCancelAckPending = false;
                        break;
                    }
                    _finishWithState(Cancelled, tr("Calibration cancelled by firmware."));
                    break;
                case MAV_RESULT_UNSUPPORTED:
                    _finishWithState(Failed, tr("Calibration unsupported."),
                                     tr("Sensor calibration command unsupported by firmware."));
                    break;
                case MAV_RESULT_TEMPORARILY_REJECTED:
                    _finishWithState(Failed, tr("Calibration rejected."),
                                     tr("Sensor unhealthy or not stationary; retry after settling."));
                    break;
                case MAV_RESULT_DENIED:
                case MAV_RESULT_FAILED:
                default:
                    _finishWithState(Failed, tr("Calibration failed."),
                                     tr("Firmware returned error code %1.").arg(ack.result));
                    break;
            }
        }
    } else if (message.msgid == MAVLINK_MSG_ID_STATUSTEXT) {
        if (!_active) {
            return;
        }
        mavlink_statustext_t st{};
        mavlink_msg_statustext_decode(&message, &st);
        const QString text =
            QString::fromUtf8(st.text, static_cast<int>(strnlen(st.text, MAVLINK_MSG_STATUSTEXT_FIELD_TEXT_LEN)))
                .trimmed();
        if (!text.isEmpty()) {
            _statusText = text;
            if (_calType == CalAccel) {
                _updateAccelPromptFromText(text);
            }
            emit stateChanged();
        }
    }
}

void VEGACalibrationController::_onTelemetryChanged()
{
    if (!_telemetry) {
        return;
    }

    if (_telemetry->imuTelemetryValid()) {
        const QVector3D g = _telemetry->gyroRadS();
        _gyroNormRadS = std::sqrt((g.x() * g.x()) + (g.y() * g.y()) + (g.z() * g.z()));
        _stillnessOk = (_gyroNormRadS <= kStillnessGyroLimitRadS);
    } else {
        _gyroNormRadS = 0.0;
        _stillnessOk = false;
    }

    if (_active && (_calType == CalRadio)) {
        if (!_telemetry->rcTelemetryValid() || (_telemetry->rcRawCount() <= 0)) {
            _finishWithState(Failed, tr("Radio calibration aborted."),
                             tr("RC receiver signal lost during calibration."));
            (void) _sendPreflightCalCommand(0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
            return;
        }
        _sampleRadioChannels();
    }

    emit liveStateChanged();
}

void VEGACalibrationController::_onArmedChanged()
{
    if (_active && _vehicle && _vehicle->armed()) {
        cancelCalibration();
    }
    emit liveStateChanged();
}

void VEGACalibrationController::_onLinkChanged()
{
    if (_active && !_isLinkConnected()) {
        _finishWithState(Failed, tr("Connection lost during calibration."),
                         tr("MAVLink link disconnected before completion."));
    }
    emit liveStateChanged();
}

bool VEGACalibrationController::_beginPreflightGuard(const QString& actionName)
{
    if (!canStart()) {
        _phaseState = Failed;
        _errorText = tr("%1 unavailable: vehicle must be connected, fresh, disarmed, and idle.").arg(actionName);
        emit stateChanged();
        return false;
    }
    return true;
}

bool VEGACalibrationController::_sendPreflightCalCommand(float p1, float p2, float p3, float p4, float p5, float p6,
                                                         float p7)
{
    if (!_vehicle) {
        return false;
    }

    SharedLinkInterfacePtr sharedLink = _vehicle->vehicleLinkManager()->primaryLink().lock();
    if (!sharedLink) {
        _finishWithState(Failed, tr("Link unavailable."), tr("Primary MAVLink link lost."));
        return false;
    }

    mavlink_message_t msg{};
    (void) mavlink_msg_command_long_pack_chan(
        MAVLinkProtocol::instance()->getSystemId(), MAVLinkProtocol::getComponentId(), sharedLink->mavlinkChannel(),
        &msg, static_cast<uint8_t>(_vehicle->id()), static_cast<uint8_t>(_vehicle->defaultComponentId()),
        MAV_CMD_PREFLIGHT_CALIBRATION, 0, p1, p2, p3, p4, p5, p6, p7);
    (void) _vehicle->sendMessageOnLinkThreadSafe(sharedLink.get(), msg);
    return true;
}

void VEGACalibrationController::_finishWithState(PhaseState endState, const QString& statusMsg, const QString& errorMsg,
                                                 bool refreshParams)
{
    _active = false;
    _phaseState = endState;
    _progressPct = (endState == Completed) ? 100 : 0;
    _statusText = statusMsg;
    _errorText = errorMsg;
    if (endState == Completed) {
        _instructionText = tr("Parameters updated in firmware RAM. Save to Flash to persist across reboot.");
    } else if (endState == Cancelled) {
        _instructionText.clear();
    }
    emit stateChanged();
    emit liveStateChanged();

    if (refreshParams && _paramController) {
        _paramController->refreshParameters();
    }
}

void VEGACalibrationController::_updateAccelPromptFromText(const QString& text)
{
    const QString upper = text.toUpper();
    int detectedStep = -1;
    if (upper.contains(QLatin1String("LEVEL"))) {
        detectedStep = 0;
    } else if (upper.contains(QLatin1String("LEFT"))) {
        detectedStep = 1;
    } else if (upper.contains(QLatin1String("RIGHT"))) {
        detectedStep = 2;
    } else if (upper.contains(QLatin1String("NOSE DOWN"))) {
        detectedStep = 3;
    } else if (upper.contains(QLatin1String("NOSE UP"))) {
        detectedStep = 4;
    } else if (upper.contains(QLatin1String("UPSIDE")) || upper.contains(QLatin1String("INVERTED")) ||
               upper.contains(QLatin1String("BACK"))) {
        detectedStep = 5;
    }

    if ((detectedStep >= 0) && (detectedStep >= _accelStep)) {
        for (int s = 0; s < detectedStep; ++s) {
            _accelStepsDone[static_cast<size_t>(s)] = true;
        }
        _accelStep = detectedStep;
        _instructionText = QString::fromLatin1(kAccelStepLabels[static_cast<size_t>(detectedStep)]);
        _progressPct = 10 + (_accelStep * 14);
    }
}

void VEGACalibrationController::_sampleRadioChannels()
{
    if (!_telemetry || !_telemetry->rcTelemetryValid()) {
        return;
    }

    const QVariantList ch = _telemetry->rcChannels();
    bool changed = false;
    for (size_t i = 0; i < 4; ++i) {
        if (static_cast<qsizetype>(i) >= ch.size()) {
            continue;
        }
        const int pulse = ch.at(static_cast<qsizetype>(i)).toInt();
        if ((pulse < 700) || (pulse > 2300)) {
            continue;
        }
        if (pulse < _radioMinUs[i]) {
            _radioMinUs[i] = pulse;
            changed = true;
        }
        if (pulse > _radioMaxUs[i]) {
            _radioMaxUs[i] = pulse;
            changed = true;
        }
        if (_radioTrimUs[i] != pulse) {
            _radioTrimUs[i] = pulse;
            changed = true;
        }
    }
    if (changed) {
        emit radioCaptureChanged();
    }
}

bool VEGACalibrationController::_isLinkConnected() const
{
    if (!_vehicle) {
        return false;
    }
    VehicleLinkManager* const linkMgr = _vehicle->vehicleLinkManager();
    return linkMgr && !linkMgr->primaryLink().expired() && !linkMgr->communicationLost();
}
