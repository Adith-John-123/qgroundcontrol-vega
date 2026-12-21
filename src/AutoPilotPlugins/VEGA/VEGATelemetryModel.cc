#include "VEGATelemetryModel.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

#include <QtCore/QDateTime>
#include <QtCore/QVariantMap>
#include <QtCore/QtMath>
#include <QtCore/QtNumeric>

#include "BatteryFactGroupListModel.h"
#include "Fact.h"
#include "FactGroup.h"
#include "FirmwarePlugin.h"
#include "MAVLinkLib.h"
#include "MavlinkSettings.h"
#include "MissionCommandTree.h"
#include "MissionManager.h"
#include "ParameterManager.h"
#include "QGCLoggingCategory.h"
#include "QGCMAVLink.h"
#include "QmlObjectListModel.h"
#include "SettingsManager.h"
#include "Vehicle.h"
#include "VehicleFactGroup.h"
#include "VehicleLinkManager.h"
#include "VehicleTypes.h"

QGC_LOGGING_CATEGORY(VEGATelemetryModelLog, "AutoPilotPlugins.VEGA.VEGATelemetryModel")

namespace {

constexpr uint16_t kHighresImuAccelGyroMask = 0x003FU;
constexpr uint16_t kHighresImuBaroMask = 0x0200U;
constexpr uint16_t kHighresImuTempMask = 0x1000U;

// Fallback power monitor constants before confirmed BATT_* parameters are loaded from vehicle.
constexpr double kPowerMinValidV = 0.5;
constexpr double kPowerWarnLowV = 10.50;
constexpr double kPowerCritLowV = 9.90;
constexpr double kPowerWarnHighV = 12.75;
constexpr double kPowerCritHighV = 13.05;
constexpr double kPowerMaxRippleMv = 600.0;
constexpr int kPowerAdcFullScaleMv = 13200;
constexpr int kPowerMaxDeltaMv = 400;

constexpr std::array<const char*, 8> kPowerParamNames = {
    "BATT_ADC_FS_MV",  "BATT_PRES_MV",    "BATT_WARN_LO_MV", "BATT_CRIT_LO_MV",
    "BATT_WARN_HI_MV", "BATT_CRIT_HI_MV", "BATT_MAX_DV_MV",  "BATT_RIPPLE_MV",
};

struct PrearmBitDescriptor
{
    int bit;
    const char* key;
    const char* label;
    const char* detail;
    const char* sectionId;
    const char* severity;
    const char* subsystem;
    const char* fixCategory;
    const char* why;
    const char* action;
};

constexpr std::array<PrearmBitDescriptor, 13> kPrearmBitDescriptors = {{
    {0, "IMU", "IMU",
     "Hardware · No valid motion sample for stabilization. Check MPU6050 power, "
     "wiring and I2C detection.",
     "sensors", "Critical", "Sensors (IMU)", "Hardware",
     "Attitude stabilization cannot run without valid accel/gyro samples.",
     "Verify MPU6050 power, SDA/SCL wiring, pull-ups, and I2C1 detection at 0x68."},
    {1, "BARO", "Barometer",
     "Hardware · Pressure or height is invalid. Check the barometer and wait "
     "for a stable height reference.",
     "sensors", "Warning", "Sensors (Barometer)", "Hardware",
     "Altitude-hold, takeoff, and landing modes depend on valid DPS368 pressure.",
     "Check DPS368 I2C wiring/address and wait for baseline warmup."},
    {2, "BATTERY", "Battery",
     "Power · Critical supply condition. Check the pack, voltage divider and "
     "warning limits before use.",
     "power", "Critical", "Power", "Hardware / Configuration",
     "Low or critical pack voltage risks brownout or reset in flight.",
     "Check battery charge, wiring, BATT_ADC_FS_MV scaling, and BATT_CRIT_LO_MV."},
    {3, "CALIB", "Calibration",
     "Calibration · Sensors or RC are not ready. Review calibration progress "
     "and complete the required steps.",
     "sensors", "Warning", "Calibration", "Configuration",
     "Active or incomplete calibration locks arming to prevent bad offsets.",
     "Finish or cancel the active calibration on Sensors or Radio."},
    {4, "HEALTH", "System Health",
     "System · Critical health state. Check power, thermal events and task "
     "overruns before restarting.",
     "intelligence", "Critical", "System Health", "Firmware / Hardware",
     "Firmware health monitor detected a critical runtime condition.",
     "Inspect SYS_HLTH, STATUSTEXT, CPU/task timings, and error counters in Flight Intelligence."},
    {5, "GPS", "GNSS",
     "Hardware · Navigation needs position. Check receiver traffic, antenna and "
     "outdoor 3D fix.",
     "sensors", "Warning", "Navigation (GNSS)", "Hardware",
     "Position-dependent modes (Loiter/RTL/Auto/Guided) require a 3D fix.",
     "Check uBlox UART1 wiring, sky view, and wait for 3D fix."},
    {6, "AIRBORNE", "In-Flight Guard",
     "Operating state · Ground-only action blocked. Confirm the aircraft has "
     "landed and is disarmed.",
     "safety", "Warning", "Operating State", "Operating State",
     "Ground-only commands are blocked while airborne.",
     "Ensure the aircraft is landed, stationary, and disarmed."},
    {7, "ATTITUDE", "Attitude",
     "Estimation · Attitude unavailable. Check IMU health and board "
     "orientation, then wait for alignment.",
     "sensors", "Critical", "Attitude Estimator", "Hardware / Configuration",
     "The 6-DOF attitude estimator cannot compute roll/pitch without valid IMU input.",
     "Restore healthy IMU data, check BRD_ROT, and wait for alignment."},
    {8, "ACTUATOR", "Actuators / Motors",
     "Hardware / configuration · PWM disabled or faulty. Check mapping and "
     "timer status with propellers removed.",
     "motors", "Critical", "Motors / PWM", "Configuration / Firmware",
     "Motor outputs are disabled (MOTOR_ENABLE=0) or PWM driver is not ready.",
     "Review Motors page and MOTOR_ENABLE with propellers removed."},
    {9, "RC", "RC Link",
     "Radio · No usable RC input. Check the SBUS build profile, receiver power, "
     "wiring and channels.",
     "radio", "Warning", "Radio (RC)", "Hardware / Firmware",
     "No valid RC link is available for manual override or failsafe recovery.",
     "Verify SBUS firmware profile (RC_PROTO_CAP), receiver power, and inversion."},
    {10, "BENCH", "Bench Lock",
     "Configuration · Flight lock prevents arming. Keep it engaged during bench "
     "work. PWM may still be present.",
     "motors", "Info", "Safety Interlock", "Configuration",
     "FLIGHT_UNLOCK=0 deliberately prevents arming during bench testing.",
     "Keep engaged on the bench; change only for cleared flight testing."},
    {11, "STORAGE", "Storage Fallback",
     "Storage · Persistent settings unavailable. Review defaults and check U5 "
     "availability before saving.",
     "parameters", "Warning", "Parameter Storage", "Configuration / Hardware",
     "No valid A/B parameter sector was loaded from U5 SPI3 NOR flash.",
     "Review Parameters and click Save to Flash to write an initial valid sector."},
    {12, "REBOOT", "Reboot Required",
     "Configuration · Geometry or orientation differs from boot. Verify "
     "persistence and reboot before relying on the mixer.",
     "frame", "Warning", "Frame / Orientation", "Configuration",
     "FRAME_CLASS, FRAME_TYPE, or BRD_ROT changed in RAM since boot.",
     "Save Parameters to Flash and reboot the board to apply the booted config."},
}};

bool isPowerParamName(const QString& name)
{
    return std::any_of(kPowerParamNames.cbegin(), kPowerParamNames.cend(),
                       [&name](const char* paramName) { return name == QLatin1String(paramName); });
}

QString telemetrySdStatusToString(int status)
{
    if (status < 0) {
        return QStringLiteral("Unsupported");
    }
    switch (status) {
        case 0:
            return QStringLiteral("Not Mounted / Idle");
        case 1:
            return QStringLiteral("Ready");
        case 2:
            return QStringLiteral("Recording");
        case 3:
            return QStringLiteral("Fault");
        default:
            return QStringLiteral("Status %1").arg(status);
    }
}

bool setTelemetryBool(bool& field, bool next)
{
    if (field == next) {
        return false;
    }
    field = next;
    return true;
}

bool setTelemetryInt(int& field, int next)
{
    if (field == next) {
        return false;
    }
    field = next;
    return true;
}

bool setTelemetryDouble(double& field, double next)
{
    if (qIsNaN(field) && qIsNaN(next)) {
        return false;
    }
    if (field == next) {
        return false;
    }
    field = next;
    return true;
}

bool setTelemetryString(QString& field, const QString& next)
{
    if (field == next) {
        return false;
    }
    field = next;
    return true;
}

bool setTelemetryVec3(QVector3D& field, const QVector3D& next)
{
    if (field == next) {
        return false;
    }
    field = next;
    return true;
}

QString telemetrySystemStatusToString(uint8_t mavState)
{
    switch (mavState) {
        case MAV_STATE_UNINIT:
            return QStringLiteral("Uninit");
        case MAV_STATE_BOOT:
            return QStringLiteral("Boot");
        case MAV_STATE_CALIBRATING:
            return QStringLiteral("Calibrating");
        case MAV_STATE_STANDBY:
            return QStringLiteral("Standby");
        case MAV_STATE_ACTIVE:
            return QStringLiteral("Active");
        case MAV_STATE_CRITICAL:
            return QStringLiteral("Critical");
        case MAV_STATE_EMERGENCY:
            return QStringLiteral("Emergency");
        case MAV_STATE_POWEROFF:
            return QStringLiteral("Poweroff");
        case MAV_STATE_FLIGHT_TERMINATION:
            return QStringLiteral("Flight Termination");
        default:
            return QStringLiteral("Unknown");
    }
}

QString telemetryGnssFixToString(int fixType)
{
    switch (fixType) {
        case GPS_FIX_TYPE_NO_GPS:
            return QStringLiteral("No GPS");
        case GPS_FIX_TYPE_NO_FIX:
            return QStringLiteral("No Fix");
        case GPS_FIX_TYPE_2D_FIX:
            return QStringLiteral("2D Fix");
        case GPS_FIX_TYPE_3D_FIX:
            return QStringLiteral("3D Fix");
        case GPS_FIX_TYPE_DGPS:
            return QStringLiteral("DGPS");
        case GPS_FIX_TYPE_RTK_FLOAT:
            return QStringLiteral("RTK Float");
        case GPS_FIX_TYPE_RTK_FIXED:
            return QStringLiteral("RTK Fixed");
        default:
            return QStringLiteral("Unknown");
    }
}

QString telemetrySysHealthCodeToString(int code)
{
    switch (code) {
        case 0:
            return QStringLiteral("Normal");
        case 1:
            return QStringLiteral("Warning");
        case 2:
            return QStringLiteral("Critical");
        default:
            return QStringLiteral("Unknown");
    }
}

QString telemetrySeverityToString(uint8_t severity)
{
    switch (severity) {
        case MAV_SEVERITY_EMERGENCY:
            return QStringLiteral("Emergency");
        case MAV_SEVERITY_ALERT:
            return QStringLiteral("Alert");
        case MAV_SEVERITY_CRITICAL:
            return QStringLiteral("Critical");
        case MAV_SEVERITY_ERROR:
            return QStringLiteral("Error");
        case MAV_SEVERITY_WARNING:
            return QStringLiteral("Warning");
        case MAV_SEVERITY_NOTICE:
            return QStringLiteral("Notice");
        case MAV_SEVERITY_INFO:
            return QStringLiteral("Info");
        case MAV_SEVERITY_DEBUG:
            return QStringLiteral("Debug");
        default:
            return QStringLiteral("Unknown");
    }
}

QString extractTelemetryNvfName(const char* rawName, size_t maxLen)
{
    const size_t len = strnlen(rawName, maxLen);
    return QString::fromLatin1(rawName, static_cast<int>(len));
}

QString extractTelemetryStatusText(const mavlink_statustext_t& msg)
{
    const size_t len = strnlen(msg.text, sizeof(msg.text));
    return QString::fromUtf8(msg.text, static_cast<int>(len)).trimmed();
}

}  // namespace

VEGATelemetryModel::VEGATelemetryModel(Vehicle* vehicle, QObject* parent)
    : QObject(parent)
    , _vehicle(vehicle)
{
    if (!_vehicle) {
        qCWarning(VEGATelemetryModelLog) << "Constructed with null Vehicle";
        return;
    }

    _rxClock.start();
    _staleWatchdogTimer.setInterval(500);
    connect(&_staleWatchdogTimer, &QTimer::timeout, this, &VEGATelemetryModel::_onStaleWatchdogTimeout);
    _staleWatchdogTimer.start();

    _connectVehicleSignals();
    _connectPowerParameters();
    _connectPrimaryBatteryFallback();
    _updateLinkActiveState();
    _onVehicleModeOrArmChanged();
    _applyConfirmedPowerSettings();
    _syncBatteryFromSources();
    _updatePowerHealthView();
}

VEGATelemetryModel::~VEGATelemetryModel() = default;

int VEGATelemetryModel::defaultComponentId() const
{
    return _vehicle ? _vehicle->defaultComponentId() : 0;
}

QVariantList VEGATelemetryModel::decodePrearmMask(quint32 mask)
{
    QVariantList blockers;
    if (mask == 0U) {
        return blockers;
    }

    for (const PrearmBitDescriptor& desc : kPrearmBitDescriptors) {
        const quint32 bitMask = (1U << desc.bit);
        if ((mask & bitMask) != 0U) {
            QVariantMap item;
            item.insert(QStringLiteral("bit"), desc.bit);
            item.insert(QStringLiteral("mask"), static_cast<quint32>(bitMask));
            item.insert(QStringLiteral("key"), QString::fromLatin1(desc.key));
            item.insert(QStringLiteral("label"), QString::fromLatin1(desc.label));
            item.insert(QStringLiteral("detail"), QString::fromLatin1(desc.detail));
            item.insert(QStringLiteral("sectionId"), QString::fromLatin1(desc.sectionId));
            item.insert(QStringLiteral("severity"), QString::fromLatin1(desc.severity));
            item.insert(QStringLiteral("subsystem"), QString::fromLatin1(desc.subsystem));
            item.insert(QStringLiteral("fixCategory"), QString::fromLatin1(desc.fixCategory));
            item.insert(QStringLiteral("why"), QString::fromLatin1(desc.why));
            item.insert(QStringLiteral("action"), QString::fromLatin1(desc.action));
            blockers.append(item);
        }
    }

    for (int bit = 13; bit < 32; ++bit) {
        const quint32 bitMask = (1U << bit);
        if ((mask & bitMask) != 0U) {
            QVariantMap item;
            item.insert(QStringLiteral("bit"), bit);
            item.insert(QStringLiteral("mask"), static_cast<quint32>(bitMask));
            item.insert(QStringLiteral("key"), QStringLiteral("BIT_%1").arg(bit));
            item.insert(QStringLiteral("label"), QStringLiteral("Blocker Bit %1").arg(bit));
            item.insert(QStringLiteral("detail"), QStringLiteral("Firmware · Unknown check %1. Keep disarmed and verify the firmware revision and status log.").arg(bit));
            item.insert(QStringLiteral("sectionId"), QStringLiteral("intelligence"));
            item.insert(QStringLiteral("severity"), QStringLiteral("Warning"));
            item.insert(QStringLiteral("subsystem"), QStringLiteral("Firmware"));
            item.insert(QStringLiteral("fixCategory"), QStringLiteral("Firmware"));
            item.insert(QStringLiteral("why"), QStringLiteral("Undocumented pre-arm bit asserted by firmware."));
            item.insert(QStringLiteral("action"), QStringLiteral("Keep disarmed and inspect firmware revision and STATUSTEXT log."));
            blockers.append(item);
        }
    }

    return blockers;
}

void VEGATelemetryModel::clearHealthLog()
{
    if (_healthLog.isEmpty()) {
        return;
    }

    _healthLog.clear();
    emit healthLogChanged();
}

void VEGATelemetryModel::clearCommandHistory()
{
    if (_commandHistory.isEmpty() && (_unexpectedAckCount == 0)) {
        return;
    }

    _commandHistory.clear();
    _unexpectedAckCount = 0;
    emit commandHistoryChanged();
}

void VEGATelemetryModel::requestAutopilotCapabilities()
{
    if (!_vehicle || !_linkActive) {
        _appendCommandHistory(MAV_CMD_REQUEST_AUTOPILOT_CAPABILITIES, QStringLiteral("No Link"),
                              tr("Cannot request AUTOPILOT_VERSION while link is inactive"), true);
        return;
    }

    _vehicle->sendMavCommand(_vehicle->defaultComponentId(), MAV_CMD_REQUEST_AUTOPILOT_CAPABILITIES, false, 1.0f);
}

void VEGATelemetryModel::requestTelemetrySnapshot(int messageId)
{
    if (!_vehicle || !_linkActive) {
        _appendCommandHistory(MAV_CMD_REQUEST_MESSAGE, QStringLiteral("No Link"),
                              tr("Cannot request MAVLink message %1 while link is inactive").arg(messageId), true);
        return;
    }

    _vehicle->sendMavCommand(_vehicle->defaultComponentId(), MAV_CMD_REQUEST_MESSAGE, false,
                             static_cast<float>(messageId));
}

void VEGATelemetryModel::refreshMissionFromVehicle()
{
    if (!_vehicle || !_linkActive || _telemetryStale) {
        _missionSyncStatus = tr("Disconnected");
        _missionLastError = tr("Wait for fresh vehicle telemetry before requesting a mission.");
        emit missionStatusChanged();
        return;
    }

    MissionManager* const missionMgr = _vehicle->missionManager();
    if (!missionMgr || missionMgr->inProgress()) {
        return;
    }

    _missionSyncStatus = tr("Downloading");
    _missionLastError.clear();
    emit missionStatusChanged();
    missionMgr->loadFromVehicle();
}

void VEGATelemetryModel::probeCommand(int commandId, float param1)
{
    if (!_vehicle || !_linkActive) {
        _appendCommandHistory(commandId, QStringLiteral("No Link"),
                              tr("Cannot transmit command while link is inactive"), true);
        return;
    }

    if (commandId != MAV_CMD_REQUEST_MESSAGE && commandId != MAV_CMD_REQUEST_AUTOPILOT_CAPABILITIES) {
        _appendCommandHistory(commandId, tr("Blocked"), tr("Only diagnostic requests can be probed."), true);
        return;
    }

    _vehicle->sendMavCommand(_vehicle->defaultComponentId(), static_cast<MAV_CMD>(commandId), false, param1);
}

void VEGATelemetryModel::setStaleTimeoutMs(int timeoutMs)
{
    _staleTimeoutMs = qMax(50, timeoutMs);
    evaluateStaleness();
}

void VEGATelemetryModel::evaluateStaleness()
{
    _onStaleWatchdogTimeout();
}

bool VEGATelemetryModel::missionUploadSupported() const
{
    if (!_vehicle) {
        return false;
    }

    const FirmwarePlugin* const plugin = _vehicle->firmwarePlugin();
    return plugin ? plugin->supportsMissionUpload(_vehicle) : false;
}

bool VEGATelemetryModel::tlogSaveEnabled() const
{
    MavlinkSettings* const mavSettings = SettingsManager::instance()->mavlinkSettings();
    return mavSettings && mavSettings->telemetrySave()->rawValue().toBool();
}

bool VEGATelemetryModel::tlogSaveNotArmedEnabled() const
{
    MavlinkSettings* const mavSettings = SettingsManager::instance()->mavlinkSettings();
    return mavSettings && mavSettings->telemetrySaveNotArmed()->rawValue().toBool();
}

QString VEGATelemetryModel::tlogStatusLabel() const
{
    if (!tlogSaveEnabled()) {
        return tr("Disabled in QGC MAVLink Settings");
    }
    if (!tlogSaveNotArmedEnabled() && !_armed) {
        return tr(
            "Active only while armed (enable 'Save telemetry log even if vehicle was not armed' for disarmed bench "
            "logs)");
    }
    return tr("Recording active (.tlog saved on disconnect)");
}

void VEGATelemetryModel::_connectVehicleSignals()
{
    if (!_vehicle) {
        return;
    }

    connect(_vehicle, &Vehicle::mavlinkMessageReceived, this, &VEGATelemetryModel::_onMavlinkMessageReceived,
            Qt::UniqueConnection);
    connect(_vehicle, &Vehicle::armedChanged, this, &VEGATelemetryModel::_onVehicleModeOrArmChanged,
            Qt::UniqueConnection);
    connect(_vehicle, &Vehicle::flightModeChanged, this, &VEGATelemetryModel::_onVehicleModeOrArmChanged,
            Qt::UniqueConnection);
    connect(_vehicle, &Vehicle::mavCommandResult, this, &VEGATelemetryModel::_onMavCommandResult, Qt::UniqueConnection);

    if (MissionManager* const missionMgr = _vehicle->missionManager()) {
        connect(missionMgr, &MissionManager::newMissionItemsAvailable, this,
                &VEGATelemetryModel::_onMissionItemsAvailable, Qt::UniqueConnection);
        connect(missionMgr, &MissionManager::error, this, &VEGATelemetryModel::_onMissionError, Qt::UniqueConnection);
        connect(missionMgr, &MissionManager::inProgressChanged, this, &VEGATelemetryModel::_onMissionInProgressChanged,
                Qt::UniqueConnection);
    }

    if (MavlinkSettings* const mavSettings = SettingsManager::instance()->mavlinkSettings()) {
        connect(mavSettings->telemetrySave(), &Fact::rawValueChanged, this, &VEGATelemetryModel::tlogSettingsChanged,
                Qt::UniqueConnection);
        connect(mavSettings->telemetrySaveNotArmed(), &Fact::rawValueChanged, this,
                &VEGATelemetryModel::tlogSettingsChanged, Qt::UniqueConnection);
    }

    if (VehicleLinkManager* const linkMgr = _vehicle->vehicleLinkManager()) {
        connect(linkMgr, &VehicleLinkManager::communicationLostChanged, this, &VEGATelemetryModel::_onLinkStateChanged,
                Qt::UniqueConnection);
        connect(linkMgr, &VehicleLinkManager::primaryLinkChanged, this, &VEGATelemetryModel::_onLinkStateChanged,
                Qt::UniqueConnection);
    }

    if (FactGroup* const vehicleFacts = _vehicle->vehicleFactGroup()) {
        if (auto* const vfg = qobject_cast<VehicleFactGroup*>(vehicleFacts)) {
            for (Fact* const fact :
                 {vfg->roll(), vfg->pitch(), vfg->heading(), vfg->rollRate(), vfg->pitchRate(), vfg->yawRate()}) {
                if (fact) {
                    connect(fact, &Fact::rawValueChanged, this, &VEGATelemetryModel::_onAttitudeFactChanged,
                            Qt::UniqueConnection);
                }
            }
        }
    }

    if (QmlObjectListModel* const batteries = _vehicle->batteries()) {
        connect(batteries, &QmlObjectListModel::countChanged, this, &VEGATelemetryModel::_onBatteriesChanged,
                Qt::UniqueConnection);
    }
}

void VEGATelemetryModel::_connectPowerParameters()
{
    if (!_vehicle) {
        return;
    }

    ParameterManager* const paramMgr = _vehicle->parameterManager();
    if (!paramMgr) {
        return;
    }

    connect(paramMgr, &ParameterManager::parametersReadyChanged, this,
            &VEGATelemetryModel::_onPowerParametersReadyChanged, Qt::UniqueConnection);
    connect(paramMgr, &ParameterManager::factAdded, this, &VEGATelemetryModel::_onPowerFactAdded, Qt::UniqueConnection);

    if (paramMgr->parametersReady()) {
        for (const char* rawName : kPowerParamNames) {
            _watchPowerParameter(QLatin1String(rawName));
        }
    }
}

void VEGATelemetryModel::_watchPowerParameter(const QString& name)
{
    if (!_vehicle) {
        return;
    }

    ParameterManager* const paramMgr = _vehicle->parameterManager();
    if (!paramMgr || !paramMgr->parameterExists(ParameterManager::defaultComponentId, name)) {
        return;
    }

    Fact* const fact = paramMgr->getParameter(ParameterManager::defaultComponentId, name);
    if (!fact) {
        return;
    }

    connect(fact, &Fact::vehicleUpdated, this, &VEGATelemetryModel::_onPowerParamUpdated, Qt::UniqueConnection);
    if (!_confirmedPowerParams.contains(name)) {
        _confirmedPowerParams.insert(name, fact->rawValue().toInt());
    }
}

void VEGATelemetryModel::_onPowerParametersReadyChanged(bool ready)
{
    if (!ready) {
        return;
    }

    for (const char* rawName : kPowerParamNames) {
        _watchPowerParameter(QLatin1String(rawName));
    }
    _applyConfirmedPowerSettings();
}

void VEGATelemetryModel::_onPowerFactAdded(int componentId, Fact* fact)
{
    if (!fact || (componentId != ParameterManager::defaultComponentId)) {
        return;
    }

    if (!isPowerParamName(fact->name())) {
        return;
    }

    connect(fact, &Fact::vehicleUpdated, this, &VEGATelemetryModel::_onPowerParamUpdated, Qt::UniqueConnection);
    if (!_confirmedPowerParams.contains(fact->name())) {
        _confirmedPowerParams.insert(fact->name(), fact->rawValue().toInt());
        _applyConfirmedPowerSettings();
    }
}

void VEGATelemetryModel::_onPowerParamUpdated(const QVariant& value)
{
    auto* const fact = qobject_cast<Fact*>(sender());
    if (!fact || !isPowerParamName(fact->name())) {
        return;
    }

    _confirmedPowerParams.insert(fact->name(), value.toInt());
    _applyConfirmedPowerSettings();
}

int VEGATelemetryModel::_confirmedPowerSetting(const QString& name, int fallback) const
{
    return _confirmedPowerParams.value(name, fallback);
}

void VEGATelemetryModel::_applyConfirmedPowerSettings()
{
    bool changed = false;

    const int presMv = qMax(0, _confirmedPowerSetting(QStringLiteral("BATT_PRES_MV"), 500));
    const double nextPresentMinV = static_cast<double>(presMv) / 1000.0;
    const double nextWarnLowV =
        static_cast<double>(qMax(0, _confirmedPowerSetting(QStringLiteral("BATT_WARN_LO_MV"), 10500))) / 1000.0;
    const double nextCritLowV =
        static_cast<double>(qMax(0, _confirmedPowerSetting(QStringLiteral("BATT_CRIT_LO_MV"), 9900))) / 1000.0;
    const double nextWarnHighV =
        static_cast<double>(qMax(0, _confirmedPowerSetting(QStringLiteral("BATT_WARN_HI_MV"), 12750))) / 1000.0;
    const double nextCritHighV =
        static_cast<double>(qMax(0, _confirmedPowerSetting(QStringLiteral("BATT_CRIT_HI_MV"), 13050))) / 1000.0;
    const double nextMaxRippleMv =
        static_cast<double>(qMax(0, _confirmedPowerSetting(QStringLiteral("BATT_RIPPLE_MV"), 600)));
    const int nextAdcFullScaleMv =
        qMax(0, _confirmedPowerSetting(QStringLiteral("BATT_ADC_FS_MV"), kPowerAdcFullScaleMv));
    const int nextMaxDeltaMv = qMax(0, _confirmedPowerSetting(QStringLiteral("BATT_MAX_DV_MV"), kPowerMaxDeltaMv));

    changed |= setTelemetryDouble(_powerPresentMinV, nextPresentMinV);
    changed |= setTelemetryDouble(_powerWarnLowV, nextWarnLowV);
    changed |= setTelemetryDouble(_powerCritLowV, nextCritLowV);
    changed |= setTelemetryDouble(_powerWarnHighV, nextWarnHighV);
    changed |= setTelemetryDouble(_powerCritHighV, nextCritHighV);
    changed |= setTelemetryDouble(_powerMaxRippleMv, nextMaxRippleMv);
    changed |= setTelemetryInt(_powerAdcFullScaleMv, nextAdcFullScaleMv);
    changed |= setTelemetryInt(_powerMaxDeltaMv, nextMaxDeltaMv);

    if (_sysStatusValid && !_telemetryStale) {
        _sysStatusVoltageValid = (_lastSysStatusVoltageMv != UINT16_MAX) && (_lastSysStatusVoltageMv > 0U) &&
                                 (static_cast<int>(_lastSysStatusVoltageMv) >= presMv);
        _sysStatusVoltageV = _sysStatusVoltageValid ? (static_cast<double>(_lastSysStatusVoltageMv) / 1000.0) : 0.0;
    }

    changed |= _syncBatteryFromSources();
    changed |= _updatePowerHealthView();

    if (changed) {
        emit telemetryChanged();
    }
}

void VEGATelemetryModel::_connectPrimaryBatteryFallback()
{
    if (!_vehicle) {
        return;
    }

    QmlObjectListModel* const batteries = _vehicle->batteries();
    if (!batteries || (batteries->count() == 0)) {
        return;
    }

    BatteryFactGroup* const primaryBattery = qobject_cast<BatteryFactGroup*>(batteries->get(0));
    if (!primaryBattery || (primaryBattery == _fallbackBattery)) {
        return;
    }

    _fallbackBattery = primaryBattery;
    for (Fact* const fact :
         {primaryBattery->voltage(), primaryBattery->current(), primaryBattery->percentRemaining()}) {
        if (fact) {
            connect(fact, &Fact::rawValueChanged, this, &VEGATelemetryModel::_onFallbackBatteryChanged,
                    Qt::UniqueConnection);
        }
    }
}

void VEGATelemetryModel::_onLinkStateChanged()
{
    const bool wasActive = _linkActive;
    _updateLinkActiveState();

    if (!_linkActive) {
        _missionItemCount = 0;
        _missionSyncStatus = tr("Disconnected");
        _missionLastError = tr("Vehicle link lost. Wait for telemetry, then sync the mission again.");
        emit missionStatusChanged();
        _resetLiveTelemetry();
        return;
    }

    if (wasActive != _linkActive) {
        emit telemetryChanged();
    }
}

void VEGATelemetryModel::_updateLinkActiveState()
{
    if (!_vehicle) {
        _linkActive = false;
        return;
    }

    VehicleLinkManager* const linkMgr = _vehicle->vehicleLinkManager();
    const bool hasPrimaryLink = linkMgr && !linkMgr->primaryLink().expired();
    const bool commLost = linkMgr && linkMgr->communicationLost();
    _linkActive = hasPrimaryLink && !commLost;
}

void VEGATelemetryModel::_resetLiveTelemetry()
{
    bool changed = false;

    _lastTelemetryTimer.invalidate();
    _statsEmitTimer.invalidate();
    _lastHeartbeatTimer.invalidate();
    changed |= setTelemetryBool(_telemetryStale, false);

    _rxSeqInitialized = false;
    _lastRxSeq = 0;
    if (_hostRxCount != 0ULL) {
        _hostRxCount = 0ULL;
        changed = true;
    }
    if (_hostLossCount != 0ULL) {
        _hostLossCount = 0ULL;
        changed = true;
    }
    changed |= setTelemetryDouble(_hostLossPercent, 0.0);
    _rxSampleTimestampsMs.clear();
    changed |= setTelemetryDouble(_rxRateHz, 0.0);
    if (_lastHeartbeatAgeMs != -1) {
        _lastHeartbeatAgeMs = -1;
        changed = true;
    }
    _prevHeartbeatClockMs = -1;
    _prevHeartbeatIntervalMs = -1.0;
    changed |= setTelemetryDouble(_heartbeatIntervalMs, 0.0);
    changed |= setTelemetryDouble(_heartbeatJitterMs, 0.0);
    _heartbeatJitterSamples = 0;

    changed |= _clearCachedStreams();

    if (changed) {
        emit telemetryChanged();
    }
}

bool VEGATelemetryModel::_clearCachedStreams()
{
    bool changed = false;

    _streamTimers.clear();
    _metricTimers.clear();
    changed |= setTelemetryInt(_rxErrors, -1);
    changed |= setTelemetryInt(_rxOverflow, -1);
    changed |= setTelemetryBool(_pressureAltitudeValid, false);
    changed |= setTelemetryBool(_armed, false);
    changed |= setTelemetryInt(_baseMode, 0);
    changed |= setTelemetryBool(_airspeedValid, false);
    changed |= setTelemetryDouble(_airspeedMs, 0.0);
    if (_customMode != 0U) {
        _customMode = 0U;
        changed = true;
    }
    changed |= setTelemetryString(_flightModeLabel, QStringLiteral("PreFlight"));

    changed |= setTelemetryBool(_sysStatusValid, false);
    changed |= setTelemetryInt(_systemStatus, -1);
    changed |= setTelemetryString(_systemStatusLabel, QStringLiteral("Unknown"));
    changed |= setTelemetryDouble(_cpuLoadPct, 0.0);
    changed |= setTelemetryDouble(_commDropRatePct, 0.0);
    changed |= setTelemetryInt(_commErrors, 0);
    changed |= setTelemetryInt(_sysErrorsCount1, 0);
    changed |= setTelemetryInt(_sysErrorsCount2, 0);
    changed |= setTelemetryInt(_sysErrorsCount3, 0);
    changed |= setTelemetryInt(_sysErrorsCount4, 0);

    _lastSysStatusVoltageMv = UINT16_MAX;
    _sysStatusVoltageValid = false;
    _sysStatusVoltageV = 0.0;
    _sysStatusCurrentKnown = false;
    _sysStatusCurrentA = 0.0;
    _sysStatusRemainingKnown = false;
    _sysStatusRemainingPct = -1;
    _imuHealthy = false;
    _baroHealthy = false;

    changed |= setTelemetryBool(_attitudeValid, false);
    changed |= setTelemetryDouble(_rollDeg, 0.0);
    changed |= setTelemetryDouble(_pitchDeg, 0.0);
    changed |= setTelemetryDouble(_yawDeg, 0.0);
    changed |= setTelemetryDouble(_rollRateDegS, 0.0);
    changed |= setTelemetryDouble(_pitchRateDegS, 0.0);
    changed |= setTelemetryDouble(_yawRateDegS, 0.0);
    changed |= setTelemetryBool(_attitudeTargetValid, false);
    changed |= setTelemetryDouble(_rateSetpointRollDegS, 0.0);
    changed |= setTelemetryDouble(_rateSetpointPitchDegS, 0.0);
    changed |= setTelemetryDouble(_rateSetpointYawDegS, 0.0);

    changed |= setTelemetryBool(_imuTelemetryValid, false);
    changed |= setTelemetryVec3(_accelMss, QVector3D());
    changed |= setTelemetryVec3(_gyroRadS, QVector3D());
    changed |= setTelemetryBool(_imuTempValid, false);
    changed |= setTelemetryDouble(_imuTempC, 0.0);
    changed |= setTelemetryBool(_scaledImuValid, false);
    changed |= setTelemetryVec3(_scaledAccelMg, QVector3D());
    changed |= setTelemetryVec3(_scaledGyroMradS, QVector3D());

    changed |= setTelemetryBool(_baroTelemetryValid, false);
    changed |= setTelemetryDouble(_absPressureHpa, 0.0);
    changed |= setTelemetryDouble(_pressureAltM, 0.0);
    changed |= setTelemetryBool(_relativeAltValid, false);
    changed |= setTelemetryDouble(_relativeAltM, 0.0);

    changed |= setTelemetryBool(_gnssTelemetryValid, false);
    changed |= setTelemetryBool(_gnssDetected, false);
    changed |= setTelemetryBool(_gnssFixValid, false);
    changed |= setTelemetryInt(_gnssFixType, 0);
    changed |= setTelemetryString(_gnssFixLabel, QStringLiteral("Unknown"));
    changed |= setTelemetryInt(_gnssSatellites, -1);
    changed |= setTelemetryDouble(_gnssLat, qQNaN());
    changed |= setTelemetryDouble(_gnssLon, qQNaN());
    changed |= setTelemetryDouble(_gnssAltMslM, qQNaN());
    changed |= setTelemetryDouble(_gnssHdop, qQNaN());
    changed |= setTelemetryDouble(_gnssVelMs, qQNaN());
    changed |= setTelemetryDouble(_gnssCogDeg, qQNaN());

    changed |= setTelemetryBool(_batteryVoltageValid, false);
    changed |= setTelemetryDouble(_batteryVoltageV, 0.0);
    changed |= setTelemetryBool(_batteryCurrentValid, false);
    changed |= setTelemetryDouble(_batteryCurrentA, 0.0);
    changed |= setTelemetryBool(_batteryRemainingValid, false);
    changed |= setTelemetryInt(_batteryRemainingPct, -1);
    changed |= setTelemetryBool(_powerRippleValid, false);
    changed |= setTelemetryDouble(_powerRippleMv, 0.0);

    _rcTimer.invalidate();
    _sbusTimer.invalidate();
    _rcChannels.clear();
    changed |= setTelemetryInt(_sbusState, -1);
    changed |= setTelemetryBool(_rcTelemetryValid, false);
    changed |= setTelemetryInt(_rcRawCount, 0);
    changed |= setTelemetryInt(_rcRssiRaw, 255);
    if (_servoTelemetryValid || !_servoOutputs.isEmpty()) {
        _servoTelemetryValid = false;
        _servoOutputs.clear();
        changed = true;
    }

    changed |= setTelemetryBool(_healthMetricsValid, false);
    changed |= setTelemetryBool(_sysHealthValid, false);
    changed |= setTelemetryInt(_sysHealthCode, -1);
    changed |= setTelemetryString(_sysHealthLabel, QStringLiteral("Unknown"));
    changed |= setTelemetryBool(_cpuPctValid, false);
    changed |= setTelemetryDouble(_cpuPct, 0.0);
    changed |= setTelemetryBool(_cpuPeakPctValid, false);
    changed |= setTelemetryDouble(_cpuPeakPct, 0.0);
    changed |= setTelemetryBool(_ramPctValid, false);
    changed |= setTelemetryDouble(_ramPct, 0.0);
    changed |= setTelemetryBool(_stackPeakValid, false);
    changed |= setTelemetryDouble(_stackPeakBytes, 0.0);
    changed |= setTelemetryBool(_boardTempValid, false);
    changed |= setTelemetryDouble(_boardTempC, 0.0);
    changed |= setTelemetryBool(_loopHzValid, false);
    changed |= setTelemetryDouble(_loopHz, 0.0);
    changed |= setTelemetryBool(_taskMaxValid, false);
    changed |= setTelemetryDouble(_taskMaxUs, 0.0);
    changed |= setTelemetryBool(_taskImuValid, false);
    changed |= setTelemetryDouble(_taskImuUs, 0.0);
    changed |= setTelemetryBool(_taskBaroValid, false);
    changed |= setTelemetryDouble(_taskBaroUs, 0.0);
    changed |= setTelemetryBool(_taskMavRxValid, false);
    changed |= setTelemetryDouble(_taskMavRxUs, 0.0);
    changed |= setTelemetryBool(_taskMavTxValid, false);
    changed |= setTelemetryDouble(_taskMavTxUs, 0.0);
    changed |= setTelemetryBool(_prearmMaskValid, false);
    if (_prearmMask != 0U) {
        _prearmMask = 0U;
        changed = true;
    }
    if (!_prearmBlockers.isEmpty()) {
        _prearmBlockers.clear();
        changed = true;
    }
    changed |= setTelemetryBool(_sdStatusValid, false);
    changed |= setTelemetryInt(_sdStatus, -1);
    changed |= setTelemetryString(_sdStatusLabel, QStringLiteral("Unsupported"));
    changed |= setTelemetryBool(_storSeqValid, false);
    changed |= setTelemetryInt(_storSeq, 0);

    changed |= _updatePowerHealthView();
    return changed;
}

void VEGATelemetryModel::_onMavlinkMessageReceived(const mavlink_message_t& message)
{
    if (!_vehicle) {
        return;
    }

    if ((message.sysid != _vehicle->id()) || (message.compid != _vehicle->defaultComponentId())) {
        return;
    }

    _updateLinkActiveState();
    if (!_linkActive) {
        return;
    }

    bool changed = false;
    bool rateSampled = false;
    _trackIncomingMavlinkStats(message, changed);

    switch (message.msgid) {
        case MAVLINK_MSG_ID_HEARTBEAT:
            _markTelemetryFresh();
            changed |= _handleHeartbeat(message);
            break;
        case MAVLINK_MSG_ID_SYS_STATUS:
            _streamTimers[message.msgid].start();
            _markTelemetryFresh();
            changed |= _handleSysStatus(message);
            break;
        case MAVLINK_MSG_ID_ATTITUDE:
            _streamTimers[message.msgid].start();
            _markTelemetryFresh();
            changed |= _handleAttitude(message);
            rateSampled = true;
            break;
        case MAVLINK_MSG_ID_ATTITUDE_TARGET:
            _streamTimers[message.msgid].start();
            _markTelemetryFresh();
            changed |= _handleAttitudeTarget(message);
            rateSampled = true;
            break;
        case MAVLINK_MSG_ID_HIGHRES_IMU:
            _streamTimers[message.msgid].start();
            _markTelemetryFresh();
            changed |= _handleHighresImu(message);
            break;
        case MAVLINK_MSG_ID_SCALED_IMU:
            _streamTimers[message.msgid].start();
            _markTelemetryFresh();
            changed |= _handleScaledImu(message);
            break;
        case MAVLINK_MSG_ID_GPS_RAW_INT:
            _streamTimers[message.msgid].start();
            _markTelemetryFresh();
            changed |= _handleGpsRawInt(message);
            break;
        case MAVLINK_MSG_ID_GLOBAL_POSITION_INT:
            _streamTimers[message.msgid].start();
            _markTelemetryFresh();
            changed |= _handleGlobalPositionInt(message);
            break;
        case MAVLINK_MSG_ID_VFR_HUD:
            _streamTimers[message.msgid].start();
            _markTelemetryFresh();
            changed |= _handleVfrHud(message);
            break;
        case MAVLINK_MSG_ID_RC_CHANNELS:
            _markTelemetryFresh();
            changed |= _handleRcChannels(message);
            break;
        case MAVLINK_MSG_ID_SERVO_OUTPUT_RAW:
            _streamTimers[message.msgid].start();
            _markTelemetryFresh();
            changed |= _handleServoOutputRaw(message);
            break;
        case MAVLINK_MSG_ID_NAMED_VALUE_FLOAT:
            _markTelemetryFresh();
            if (_handleNamedValueFloat(message)) {
                changed = true;
                rateSampled = true;
            }
            break;
        case MAVLINK_MSG_ID_NAMED_VALUE_INT:
            _markTelemetryFresh();
            changed |= _handleNamedValueInt(message);
            break;
        case MAVLINK_MSG_ID_STATUSTEXT:
            _handleStatusText(message);
            break;
        default:
            break;
    }

    if (changed) {
        emit telemetryChanged();
    }
    if (rateSampled) {
        emit rateSampleArrived();
    }
}

void VEGATelemetryModel::_pruneRxRateWindow(qint64 nowMs)
{
    while (!_rxSampleTimestampsMs.empty() && ((nowMs - _rxSampleTimestampsMs.front()) > 1000)) {
        _rxSampleTimestampsMs.pop_front();
    }
}

void VEGATelemetryModel::_trackIncomingMavlinkStats(const mavlink_message_t& message, bool& changed)
{
    if (!_rxClock.isValid()) {
        _rxClock.start();
    }
    const qint64 nowMs = _rxClock.elapsed();

    bool lossChanged = false;
    if (!_rxSeqInitialized) {
        _rxSeqInitialized = true;
        _lastRxSeq = message.seq;
    } else {
        const uint8_t delta = static_cast<uint8_t>(message.seq - _lastRxSeq);
        if (delta > 1U) {
            const uint8_t gap = static_cast<uint8_t>(delta - 1U);
            // Ignore backward/duplicate seq 0 injections in unit tests while catching real gaps.
            if (gap <= 200U) {
                _hostLossCount += gap;
                lossChanged = true;
            }
        }
        _lastRxSeq = message.seq;
    }

    ++_hostRxCount;
    const quint64 totalExpected = _hostRxCount + _hostLossCount;
    const double nextLossPct = (totalExpected > 0ULL)
                                   ? (100.0 * static_cast<double>(_hostLossCount) / static_cast<double>(totalExpected))
                                   : 0.0;
    _hostLossPercent = nextLossPct;

    _rxSampleTimestampsMs.push_back(nowMs);
    _pruneRxRateWindow(nowMs);
    _rxRateHz = static_cast<double>(_rxSampleTimestampsMs.size());
    // Coalesce high-rate RX counter/rate notifications unless a packet gap occurred.
    if (lossChanged || !_statsEmitTimer.isValid() || (_statsEmitTimer.elapsed() >= 250)) {
        _statsEmitTimer.restart();
        changed = true;
    }
}

bool VEGATelemetryModel::_handleHeartbeat(const mavlink_message_t& message)
{
    mavlink_heartbeat_t hb{};
    mavlink_msg_heartbeat_decode(&message, &hb);

    bool changed = false;
    _lastHeartbeatTimer.restart();
    if (_lastHeartbeatAgeMs != 0) {
        _lastHeartbeatAgeMs = 0;
        changed = true;
    }
    if (_rxClock.isValid()) {
        const qint64 hbNowMs = _rxClock.elapsed();
        if (_prevHeartbeatClockMs >= 0) {
            const double intervalMs = static_cast<double>(hbNowMs - _prevHeartbeatClockMs);
            changed |= setTelemetryDouble(_heartbeatIntervalMs, intervalMs);
            if (_prevHeartbeatIntervalMs >= 0.0) {
                const double instantJitter = std::abs(intervalMs - _prevHeartbeatIntervalMs);
                const double nextJitter = (_heartbeatJitterSamples == 0)
                                              ? instantJitter
                                              : (_heartbeatJitterMs + ((instantJitter - _heartbeatJitterMs) / 4.0));
                changed |= setTelemetryDouble(_heartbeatJitterMs, nextJitter);
                ++_heartbeatJitterSamples;
            }
            _prevHeartbeatIntervalMs = intervalMs;
        }
        _prevHeartbeatClockMs = hbNowMs;
    }

    changed |= setTelemetryInt(_systemStatus, static_cast<int>(hb.system_status));
    changed |= setTelemetryString(_systemStatusLabel, telemetrySystemStatusToString(hb.system_status));
    changed |= setTelemetryInt(_baseMode, static_cast<int>(hb.base_mode));
    changed |= setTelemetryBool(_armed, (hb.base_mode & MAV_MODE_FLAG_SAFETY_ARMED) != 0U);
    if (_customMode != hb.custom_mode) {
        _customMode = hb.custom_mode;
        changed = true;
    }
    if (_vehicle) {
        changed |= setTelemetryString(_flightModeLabel, _vehicle->flightMode());
    }
    changed |= _updatePowerHealthView();
    return changed;
}

bool VEGATelemetryModel::_handleSysStatus(const mavlink_message_t& message)
{
    mavlink_sys_status_t sys{};
    mavlink_msg_sys_status_decode(&message, &sys);

    bool changed = false;
    changed |= setTelemetryBool(_sysStatusValid, true);
    changed |= setTelemetryDouble(_cpuLoadPct, static_cast<double>(sys.load) / 10.0);
    changed |= setTelemetryDouble(_commDropRatePct, static_cast<double>(sys.drop_rate_comm) / 100.0);
    changed |= setTelemetryInt(_commErrors, static_cast<int>(sys.errors_comm));
    changed |= setTelemetryInt(_sysErrorsCount1, static_cast<int>(sys.errors_count1));
    changed |= setTelemetryInt(_sysErrorsCount2, static_cast<int>(sys.errors_count2));
    changed |= setTelemetryInt(_sysErrorsCount3, static_cast<int>(sys.errors_count3));
    changed |= setTelemetryInt(_sysErrorsCount4, static_cast<int>(sys.errors_count4));

    _lastSysStatusVoltageMv = sys.voltage_battery;
    const int presMv = qMax(0, _confirmedPowerSetting(QStringLiteral("BATT_PRES_MV"), 500));
    _sysStatusVoltageValid = (sys.voltage_battery != UINT16_MAX) && (sys.voltage_battery > 0U) &&
                             (static_cast<int>(sys.voltage_battery) >= presMv);
    _sysStatusVoltageV = _sysStatusVoltageValid ? (static_cast<double>(sys.voltage_battery) / 1000.0) : 0.0;
    _sysStatusCurrentKnown = (sys.current_battery != -1);
    _sysStatusCurrentA = _sysStatusCurrentKnown ? (static_cast<double>(sys.current_battery) * 0.01) : 0.0;
    _sysStatusRemainingKnown = (sys.battery_remaining >= 0) && (sys.battery_remaining <= 100);
    _sysStatusRemainingPct = _sysStatusRemainingKnown ? static_cast<int>(sys.battery_remaining) : -1;

    // Clear sensor telemetry validity if SYS_STATUS reports the sensor missing or unhealthy.
    constexpr uint32_t imuMask = MAV_SYS_STATUS_SENSOR_3D_GYRO | MAV_SYS_STATUS_SENSOR_3D_ACCEL;
    const uint32_t healthy = sys.onboard_control_sensors_present & sys.onboard_control_sensors_enabled
                             & sys.onboard_control_sensors_health;
    _imuHealthy = (healthy & imuMask) == imuMask;
    if (!_imuHealthy) {
        changed |= setTelemetryBool(_imuTelemetryValid, false);
        changed |= setTelemetryBool(_scaledImuValid, false);
    }

    constexpr uint32_t baroMask = MAV_SYS_STATUS_SENSOR_ABSOLUTE_PRESSURE;
    const bool nextBaroHealthy = (healthy & baroMask) != 0U;
    if (_baroHealthy != nextBaroHealthy) {
        _baroHealthy = nextBaroHealthy;
        changed = true;
    }
    if (!_baroHealthy) {
        changed |= setTelemetryBool(_pressureAltitudeValid, false);
        changed |= setTelemetryBool(_baroTelemetryValid, false);
        changed |= setTelemetryBool(_relativeAltValid, false);
    }

    changed |= _syncBatteryFromSources();
    changed |= _updatePowerHealthView();
    return changed;
}

bool VEGATelemetryModel::_handleAttitude(const mavlink_message_t& message)
{
    mavlink_attitude_t att{};
    mavlink_msg_attitude_decode(&message, &att);

    bool changed = false;
    const bool finiteAngles = std::isfinite(att.roll) && std::isfinite(att.pitch) && std::isfinite(att.yaw);
    changed |= setTelemetryBool(_attitudeValid, finiteAngles);
    if (finiteAngles) {
        changed |= _syncAttitudeFromFactGroup();
    }

    // ATTITUDE message also carries angular rates that VehicleFactGroup::_handleAttitude omits.
    if (std::isfinite(att.rollspeed)) {
        changed |= setTelemetryDouble(_rollRateDegS, qRadiansToDegrees(static_cast<double>(att.rollspeed)));
    }
    if (std::isfinite(att.pitchspeed)) {
        changed |= setTelemetryDouble(_pitchRateDegS, qRadiansToDegrees(static_cast<double>(att.pitchspeed)));
    }
    if (std::isfinite(att.yawspeed)) {
        changed |= setTelemetryDouble(_yawRateDegS, qRadiansToDegrees(static_cast<double>(att.yawspeed)));
    }

    return changed;
}

bool VEGATelemetryModel::_handleAttitudeTarget(const mavlink_message_t& message)
{
    mavlink_attitude_target_t target{};
    mavlink_msg_attitude_target_decode(&message, &target);

    bool changed = false;
    bool finiteRate = false;
    if (std::isfinite(target.body_roll_rate)) {
        changed |=
            setTelemetryDouble(_rateSetpointRollDegS, qRadiansToDegrees(static_cast<double>(target.body_roll_rate)));
        finiteRate = true;
    }
    if (std::isfinite(target.body_pitch_rate)) {
        changed |=
            setTelemetryDouble(_rateSetpointPitchDegS, qRadiansToDegrees(static_cast<double>(target.body_pitch_rate)));
        finiteRate = true;
    }
    if (std::isfinite(target.body_yaw_rate)) {
        changed |=
            setTelemetryDouble(_rateSetpointYawDegS, qRadiansToDegrees(static_cast<double>(target.body_yaw_rate)));
        finiteRate = true;
    }
    if (finiteRate) {
        changed |= setTelemetryBool(_attitudeTargetValid, true);
    }
    return changed;
}

void VEGATelemetryModel::_onAttitudeFactChanged()
{
    if (!_vehicle || !_linkActive || !_attitudeValid) {
        return;
    }

    if (_syncAttitudeFromFactGroup()) {
        emit telemetryChanged();
    }
}

bool VEGATelemetryModel::_syncAttitudeFromFactGroup()
{
    if (!_vehicle) {
        return false;
    }

    auto* const vfg = qobject_cast<VehicleFactGroup*>(_vehicle->vehicleFactGroup());
    if (!vfg) {
        return false;
    }

    bool changed = false;
    if (vfg->roll()) {
        const double v = vfg->roll()->rawValue().toDouble();
        if (std::isfinite(v)) {
            changed |= setTelemetryDouble(_rollDeg, v);
        }
    }
    if (vfg->pitch()) {
        const double v = vfg->pitch()->rawValue().toDouble();
        if (std::isfinite(v)) {
            changed |= setTelemetryDouble(_pitchDeg, v);
        }
    }
    if (vfg->heading()) {
        const double v = vfg->heading()->rawValue().toDouble();
        if (std::isfinite(v)) {
            changed |= setTelemetryDouble(_yawDeg, v);
        }
    }

    return changed;
}

bool VEGATelemetryModel::_handleHighresImu(const mavlink_message_t& message)
{
    mavlink_highres_imu_t imu{};
    mavlink_msg_highres_imu_decode(&message, &imu);

    bool changed = false;

    const bool hasImu = (!_sysStatusValid || _imuHealthy)
                        && (imu.fields_updated & kHighresImuAccelGyroMask) == kHighresImuAccelGyroMask
                        && std::isfinite(imu.xacc) && std::isfinite(imu.yacc) && std::isfinite(imu.zacc)
                        && std::isfinite(imu.xgyro) && std::isfinite(imu.ygyro) && std::isfinite(imu.zgyro);
    changed |= setTelemetryBool(_imuTelemetryValid, hasImu);
    if (hasImu) {
        changed |= setTelemetryVec3(_accelMss, QVector3D(imu.xacc, imu.yacc, imu.zacc));
        changed |= setTelemetryVec3(_gyroRadS, QVector3D(imu.xgyro, imu.ygyro, imu.zgyro));
    }

    const bool hasBaro = (!_sysStatusValid || _baroHealthy) && (imu.fields_updated & kHighresImuBaroMask)
                         && std::isfinite(imu.abs_pressure) && imu.abs_pressure > 0;
    changed |= setTelemetryBool(_pressureAltitudeValid, hasBaro && (imu.fields_updated & 0x0800U)
                                                       && std::isfinite(imu.pressure_alt));
    changed |= setTelemetryBool(_baroTelemetryValid, hasBaro);
    if (hasBaro) {
        changed |= setTelemetryDouble(_absPressureHpa, static_cast<double>(imu.abs_pressure));
        changed |= setTelemetryDouble(_pressureAltM, static_cast<double>(imu.pressure_alt));
    }

    const bool hasTemp = (imu.fields_updated & kHighresImuTempMask) && std::isfinite(imu.temperature);
    changed |= setTelemetryBool(_imuTempValid, hasTemp);
    if (hasTemp) {
        changed |= setTelemetryDouble(_imuTempC, static_cast<double>(imu.temperature));
    }

    return changed;
}

bool VEGATelemetryModel::_handleScaledImu(const mavlink_message_t& message)
{
    mavlink_scaled_imu_t scaled{};
    mavlink_msg_scaled_imu_decode(&message, &scaled);

    bool changed = false;
    changed |= setTelemetryBool(_scaledImuValid, !_sysStatusValid || _imuHealthy);
    changed |= setTelemetryVec3(
        _scaledAccelMg,
        QVector3D(static_cast<float>(scaled.xacc), static_cast<float>(scaled.yacc), static_cast<float>(scaled.zacc)));
    changed |=
        setTelemetryVec3(_scaledGyroMradS, QVector3D(static_cast<float>(scaled.xgyro), static_cast<float>(scaled.ygyro),
                                                     static_cast<float>(scaled.zgyro)));
    return changed;
}

bool VEGATelemetryModel::_handleGpsRawInt(const mavlink_message_t& message)
{
    mavlink_gps_raw_int_t gps{};
    mavlink_msg_gps_raw_int_decode(&message, &gps);

    const bool detected = (gps.fix_type != GPS_FIX_TYPE_NO_GPS);
    const bool fixValid = (gps.fix_type >= GPS_FIX_TYPE_2D_FIX);
    const int sats = (gps.satellites_visible == UINT8_MAX) ? -1 : static_cast<int>(gps.satellites_visible);

    const bool latValid = fixValid && (gps.lat != std::numeric_limits<int32_t>::max()) &&
                          (gps.lat != std::numeric_limits<int32_t>::min()) &&
                          (gps.lat >= -900000000) && (gps.lat <= 900000000);
    const bool lonValid = fixValid && (gps.lon != std::numeric_limits<int32_t>::max()) &&
                          (gps.lon != std::numeric_limits<int32_t>::min()) &&
                          (gps.lon >= -1800000000) && (gps.lon <= 1800000000);
    const bool altValid = fixValid && (gps.alt != std::numeric_limits<int32_t>::max()) &&
                          (gps.alt != std::numeric_limits<int32_t>::min());

    const double lat = latValid ? (static_cast<double>(gps.lat) * 1e-7) : qQNaN();
    const double lon = lonValid ? (static_cast<double>(gps.lon) * 1e-7) : qQNaN();
    const double altMsl = altValid ? (static_cast<double>(gps.alt) / 1000.0) : qQNaN();
    const double hdop = (fixValid && (gps.eph != UINT16_MAX)) ? (static_cast<double>(gps.eph) / 100.0) : qQNaN();
    const double vel = (fixValid && (gps.vel != UINT16_MAX)) ? (static_cast<double>(gps.vel) / 100.0) : qQNaN();
    const double cog =
        (fixValid && (gps.cog != UINT16_MAX) && (gps.cog <= 36000U)) ? (static_cast<double>(gps.cog) / 100.0) : qQNaN();

    bool changed = false;
    changed |= setTelemetryBool(_gnssTelemetryValid, true);
    changed |= setTelemetryBool(_gnssDetected, detected);
    changed |= setTelemetryBool(_gnssFixValid, fixValid);
    changed |= setTelemetryInt(_gnssFixType, static_cast<int>(gps.fix_type));
    changed |= setTelemetryString(_gnssFixLabel, telemetryGnssFixToString(static_cast<int>(gps.fix_type)));
    changed |= setTelemetryInt(_gnssSatellites, sats);
    changed |= setTelemetryDouble(_gnssLat, lat);
    changed |= setTelemetryDouble(_gnssLon, lon);
    changed |= setTelemetryDouble(_gnssAltMslM, altMsl);
    changed |= setTelemetryDouble(_gnssHdop, hdop);
    changed |= setTelemetryDouble(_gnssVelMs, vel);
    changed |= setTelemetryDouble(_gnssCogDeg, cog);
    return changed;
}

bool VEGATelemetryModel::_handleGlobalPositionInt(const mavlink_message_t& message)
{
    mavlink_global_position_int_t pos{};
    mavlink_msg_global_position_int_decode(&message, &pos);

    bool changed = false;
    // Firmware send_global_position_int() transmits raw relative_alt_mm sourced from DPS368 baro.
    const bool relValid = (!_sysStatusValid || _baroHealthy) &&
                          (pos.relative_alt != std::numeric_limits<int32_t>::max()) &&
                          (pos.relative_alt != std::numeric_limits<int32_t>::min());
    changed |= setTelemetryBool(_relativeAltValid, relValid);
    if (relValid) {
        changed |= setTelemetryDouble(_relativeAltM, static_cast<double>(pos.relative_alt) / 1000.0);
    }

    if (_gnssFixValid) {
        const bool mslValid = (pos.alt != std::numeric_limits<int32_t>::max()) &&
                              (pos.alt != std::numeric_limits<int32_t>::min());
        changed |= setTelemetryDouble(_gnssAltMslM, mslValid ? (static_cast<double>(pos.alt) / 1000.0) : qQNaN());
    }

    return changed;
}

bool VEGATelemetryModel::_handleRcChannels(const mavlink_message_t& message)
{
    mavlink_rc_channels_t rc{};
    mavlink_msg_rc_channels_decode(&message, &rc);

    bool changed = false;
    _rcTimer.start();
    const uint16_t values[] = {
        rc.chan1_raw,  rc.chan2_raw,  rc.chan3_raw,  rc.chan4_raw,  rc.chan5_raw,  rc.chan6_raw,
        rc.chan7_raw,  rc.chan8_raw,  rc.chan9_raw,  rc.chan10_raw, rc.chan11_raw, rc.chan12_raw,
        rc.chan13_raw, rc.chan14_raw, rc.chan15_raw, rc.chan16_raw,
    };
    QVariantList next;
    for (int i = 0; i < 16 && i < rc.chancount; ++i) {
        // Keep channel positions when one input is unavailable.
        next.append(values[i] == UINT16_MAX || values[i] == 0 ? -1 : static_cast<int>(values[i]));
    }
    if (_rcChannels != next) {
        _rcChannels = next;
        changed = true;
    }
    changed |= setTelemetryBool(_rcTelemetryValid, true);
    changed |= setTelemetryInt(_rcRawCount, static_cast<int>(next.size()));
    changed |= setTelemetryInt(_rcRssiRaw, static_cast<int>(rc.rssi));
    return changed;
}

bool VEGATelemetryModel::_handleServoOutputRaw(const mavlink_message_t& message)
{
    mavlink_servo_output_raw_t servo{};
    mavlink_msg_servo_output_raw_decode(&message, &servo);

    const QVariantList nextOutputs{
        (servo.servo1_raw == UINT16_MAX) ? -1 : static_cast<int>(servo.servo1_raw),
        (servo.servo2_raw == UINT16_MAX) ? -1 : static_cast<int>(servo.servo2_raw),
        (servo.servo3_raw == UINT16_MAX) ? -1 : static_cast<int>(servo.servo3_raw),
        (servo.servo4_raw == UINT16_MAX) ? -1 : static_cast<int>(servo.servo4_raw),
        (servo.servo5_raw == UINT16_MAX) ? -1 : static_cast<int>(servo.servo5_raw),
        (servo.servo6_raw == UINT16_MAX) ? -1 : static_cast<int>(servo.servo6_raw),
        (servo.servo7_raw == UINT16_MAX) ? -1 : static_cast<int>(servo.servo7_raw),
        (servo.servo8_raw == UINT16_MAX) ? -1 : static_cast<int>(servo.servo8_raw),
    };

    if (_servoTelemetryValid && (_servoOutputs == nextOutputs)) {
        return false;
    }

    _servoTelemetryValid = true;
    _servoOutputs = nextOutputs;
    return true;
}

bool VEGATelemetryModel::_handleNamedValueFloat(const mavlink_message_t& message)
{
    mavlink_named_value_float_t nvf{};
    mavlink_msg_named_value_float_decode(&message, &nvf);

    if (!std::isfinite(nvf.value)) {
        return false;
    }

    const QString name = extractTelemetryNvfName(nvf.name, sizeof(nvf.name));
    return _applyNamedMetric(name, static_cast<double>(nvf.value), 0, false);
}

bool VEGATelemetryModel::_handleNamedValueInt(const mavlink_message_t& message)
{
    mavlink_named_value_int_t nvi{};
    mavlink_msg_named_value_int_decode(&message, &nvi);

    const QString name = extractTelemetryNvfName(nvi.name, sizeof(nvi.name));
    return _applyNamedMetric(name, static_cast<double>(nvi.value), nvi.value, true);
}

bool VEGATelemetryModel::_applyNamedMetric(const QString& name, double val, qint32 intVal, bool isInt)
{
    if (!isInt && !std::isfinite(val)) {
        return false;
    }

    bool changed = false;

    if (name == QLatin1String("RX_ERR") && val >= 0 && val <= INT_MAX && std::trunc(val) == val) {
        _metricTimers[name].start();
        return setTelemetryInt(_rxErrors, static_cast<int>(val));
    }
    if (name == QLatin1String("RX_OVF") && val >= 0 && val <= INT_MAX && std::trunc(val) == val) {
        _metricTimers[name].start();
        return setTelemetryInt(_rxOverflow, static_cast<int>(val));
    }
    if (name == QLatin1String("SBUS_STATE")) {
        if (isInt) {
            if ((intVal < 0) || (intVal > 7)) {
                return false;
            }
            _sbusTimer.start();
            return setTelemetryInt(_sbusState, static_cast<int>(intVal));
        }
        if ((val < 0.0) || (val > 7.0) || (std::trunc(val) != val)) {
            return false;
        }
        _sbusTimer.start();
        return setTelemetryInt(_sbusState, static_cast<int>(val));
    }

    if (name == QLatin1String("PREARM_MSK")) {
        quint32 nextMask = 0U;
        if (isInt) {
            nextMask = static_cast<quint32>(intVal);
        } else {
            if ((val < 0.0) || (val > 4294967295.0) || (std::trunc(val) != val)) {
                return false;
            }
            nextMask = static_cast<quint32>(std::llround(val));
        }
        _metricTimers[name].start();
        const bool wasValid = _prearmMaskValid;
        changed |= setTelemetryBool(_healthMetricsValid, true);
        changed |= setTelemetryBool(_prearmMaskValid, true);
        if (!wasValid || (_prearmMask != nextMask)) {
            _prearmMask = nextMask;
            _prearmBlockers = decodePrearmMask(nextMask);
            changed = true;
        }
        return changed;
    }

    if (name == QLatin1String("SD_STATUS")) {
        _metricTimers[name].start();
        const int statusCode = isInt ? static_cast<int>(intVal) : static_cast<int>(std::lround(val));
        changed |= setTelemetryBool(_healthMetricsValid, true);
        changed |= setTelemetryBool(_sdStatusValid, true);
        changed |= setTelemetryInt(_sdStatus, statusCode);
        changed |= setTelemetryString(_sdStatusLabel, telemetrySdStatusToString(statusCode));
        return changed;
    }

    if (name == QLatin1String("STOR_SEQ")) {
        _metricTimers[name].start();
        const int seq = isInt ? static_cast<int>(intVal) : static_cast<int>(std::lround(val));
        changed |= setTelemetryBool(_healthMetricsValid, true);
        changed |= setTelemetryBool(_storSeqValid, true);
        changed |= setTelemetryInt(_storSeq, seq);
        return changed;
    }

    if (name == QLatin1String("SYS_HLTH")) {
        _metricTimers[name].start();
        const int code = isInt ? static_cast<int>(intVal) : static_cast<int>(std::lround(val));
        changed |= setTelemetryBool(_healthMetricsValid, true);
        changed |= setTelemetryBool(_sysHealthValid, true);
        changed |= setTelemetryInt(_sysHealthCode, code);
        changed |= setTelemetryString(_sysHealthLabel, telemetrySysHealthCodeToString(code));
        changed |= _updatePowerHealthView();
    } else if (name == QLatin1String("CPU_PCT")) {
        _metricTimers[name].start();
        changed |= setTelemetryBool(_healthMetricsValid, true);
        changed |= setTelemetryBool(_cpuPctValid, true);
        changed |= setTelemetryDouble(_cpuPct, val);
    } else if (name == QLatin1String("CPU_PEAK")) {
        _metricTimers[name].start();
        changed |= setTelemetryBool(_healthMetricsValid, true);
        changed |= setTelemetryBool(_cpuPeakPctValid, true);
        changed |= setTelemetryDouble(_cpuPeakPct, val);
    } else if (name == QLatin1String("RAM_PCT")) {
        _metricTimers[name].start();
        changed |= setTelemetryBool(_healthMetricsValid, true);
        changed |= setTelemetryBool(_ramPctValid, true);
        changed |= setTelemetryDouble(_ramPct, val);
    } else if (name == QLatin1String("STK_PEAK")) {
        _metricTimers[name].start();
        changed |= setTelemetryBool(_healthMetricsValid, true);
        changed |= setTelemetryBool(_stackPeakValid, true);
        changed |= setTelemetryDouble(_stackPeakBytes, val);
    } else if (name == QLatin1String("TMP_BRD")) {
        _metricTimers[name].start();
        changed |= setTelemetryBool(_healthMetricsValid, true);
        changed |= setTelemetryBool(_boardTempValid, true);
        changed |= setTelemetryDouble(_boardTempC, val);
    } else if (name == QLatin1String("PWR_RIP")) {
        _metricTimers[name].start();
        changed |= setTelemetryBool(_healthMetricsValid, true);
        changed |= setTelemetryBool(_powerRippleValid, true);
        changed |= setTelemetryDouble(_powerRippleMv, val);
        changed |= _updatePowerHealthView();
    } else if (name == QLatin1String("LOOP_HZ")) {
        _metricTimers[name].start();
        changed |= setTelemetryBool(_healthMetricsValid, true);
        changed |= setTelemetryBool(_loopHzValid, true);
        changed |= setTelemetryDouble(_loopHz, val);
    } else if (name == QLatin1String("TASK_MAX")) {
        _metricTimers[name].start();
        changed |= setTelemetryBool(_healthMetricsValid, true);
        changed |= setTelemetryBool(_taskMaxValid, true);
        changed |= setTelemetryDouble(_taskMaxUs, val);
    } else if (name == QLatin1String("T_IMU")) {
        _metricTimers[name].start();
        changed |= setTelemetryBool(_healthMetricsValid, true);
        changed |= setTelemetryBool(_taskImuValid, true);
        changed |= setTelemetryDouble(_taskImuUs, val);
    } else if (name == QLatin1String("T_BARO")) {
        _metricTimers[name].start();
        changed |= setTelemetryBool(_healthMetricsValid, true);
        changed |= setTelemetryBool(_taskBaroValid, true);
        changed |= setTelemetryDouble(_taskBaroUs, val);
    } else if (name == QLatin1String("T_MAVRX")) {
        _metricTimers[name].start();
        changed |= setTelemetryBool(_healthMetricsValid, true);
        changed |= setTelemetryBool(_taskMavRxValid, true);
        changed |= setTelemetryDouble(_taskMavRxUs, val);
    } else if (name == QLatin1String("T_MAVTX")) {
        _metricTimers[name].start();
        changed |= setTelemetryBool(_healthMetricsValid, true);
        changed |= setTelemetryBool(_taskMavTxValid, true);
        changed |= setTelemetryDouble(_taskMavTxUs, val);
    } else if (name == QLatin1String("SP_RLL")) {
        changed |= setTelemetryBool(_attitudeTargetValid, true);
        changed |= setTelemetryDouble(_rateSetpointRollDegS, qRadiansToDegrees(val));
    } else if (name == QLatin1String("SP_PIT")) {
        changed |= setTelemetryBool(_attitudeTargetValid, true);
        changed |= setTelemetryDouble(_rateSetpointPitchDegS, qRadiansToDegrees(val));
    } else if (name == QLatin1String("SP_YAW")) {
        changed |= setTelemetryBool(_attitudeTargetValid, true);
        changed |= setTelemetryDouble(_rateSetpointYawDegS, qRadiansToDegrees(val));
    }

    return changed;
}

void VEGATelemetryModel::_handleStatusText(const mavlink_message_t& message)
{
    mavlink_statustext_t status{};
    mavlink_msg_statustext_decode(&message, &status);

    const QString text = extractTelemetryStatusText(status);
    if (text.isEmpty()) {
        return;
    }

    QVariantMap entry;
    entry.insert(QStringLiteral("severity"), static_cast<int>(status.severity));
    entry.insert(QStringLiteral("severityLabel"), telemetrySeverityToString(status.severity));
    entry.insert(QStringLiteral("text"), text);
    entry.insert(QStringLiteral("timestamp"), QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")));
    entry.insert(QStringLiteral("isCritical"), status.severity <= MAV_SEVERITY_CRITICAL);
    entry.insert(QStringLiteral("isWarning"),
                 (status.severity == MAV_SEVERITY_ERROR) || (status.severity == MAV_SEVERITY_WARNING));

    _healthLog.prepend(entry);
    while (_healthLog.size() > MAX_HEALTH_LOG_ENTRIES) {
        _healthLog.removeLast();
    }

    emit healthLogChanged();
}

void VEGATelemetryModel::_onBatteriesChanged()
{
    _connectPrimaryBatteryFallback();
    _onFallbackBatteryChanged();
}

void VEGATelemetryModel::_onFallbackBatteryChanged()
{
    if (!_vehicle || !_linkActive || _telemetryStale) {
        return;
    }

    bool changed = _syncBatteryFromSources();
    changed |= _updatePowerHealthView();
    if (changed) {
        emit telemetryChanged();
    }
}

bool VEGATelemetryModel::_syncBatteryFromSources()
{
    _connectPrimaryBatteryFallback();

    bool nextVoltageValid = false;
    double nextVoltageV = 0.0;
    bool nextCurrentValid = false;
    double nextCurrentA = 0.0;
    bool nextRemainingValid = false;
    int nextRemainingPct = -1;

    if (_linkActive && !_telemetryStale && _sysStatusValid) {
        nextVoltageValid = _sysStatusVoltageValid;
        nextVoltageV = _sysStatusVoltageV;
        nextCurrentValid = _sysStatusCurrentKnown;
        nextCurrentA = _sysStatusCurrentA;
        nextRemainingValid = _sysStatusRemainingKnown;
        nextRemainingPct = _sysStatusRemainingPct;
    }

    bool changed = false;
    changed |= setTelemetryBool(_batteryVoltageValid, nextVoltageValid);
    changed |= setTelemetryDouble(_batteryVoltageV, nextVoltageV);
    changed |= setTelemetryBool(_batteryCurrentValid, nextCurrentValid);
    changed |= setTelemetryDouble(_batteryCurrentA, nextCurrentA);
    changed |= setTelemetryBool(_batteryRemainingValid, nextRemainingValid);
    changed |= setTelemetryInt(_batteryRemainingPct, nextRemainingPct);
    return changed;
}

bool VEGATelemetryModel::_updatePowerHealthView()
{
    PowerHealthState nextState = PowerHealthState::Unknown;
    QString nextLabel = QStringLiteral("Unknown");
    QString nextDetail = QStringLiteral("Awaiting SYS_STATUS power telemetry");

    if (!_linkActive || _telemetryStale || !_sysStatusValid) {
        nextState = PowerHealthState::Unknown;
        nextLabel = QStringLiteral("Unknown");
        if (!_linkActive) {
            nextDetail = tr("Link inactive");
        } else if (_telemetryStale) {
            nextDetail = tr("Telemetry stale — cached power readings cleared");
        } else {
            nextDetail = tr("Awaiting SYS_STATUS power telemetry");
        }
    } else if (!_batteryVoltageValid) {
        nextState = PowerHealthState::NotDetected;
        nextLabel = QStringLiteral("Not Detected");
        nextDetail = tr("Voltage below %1 V presence threshold or UINT16_MAX (bench USB / no divider)")
                         .arg(_powerPresentMinV, 0, 'f', 2);
    } else if ((_batteryVoltageV < _powerCritLowV) || (_batteryVoltageV > _powerCritHighV)) {
        nextState = PowerHealthState::Critical;
        nextLabel = QStringLiteral("Critical");
        nextDetail = tr("Pack %1 V outside critical limits (%2–%3 V)")
                         .arg(_batteryVoltageV, 0, 'f', 2)
                         .arg(_powerCritLowV, 0, 'f', 2)
                         .arg(_powerCritHighV, 0, 'f', 2);
    } else if ((_batteryVoltageV < _powerWarnLowV) || (_batteryVoltageV > _powerWarnHighV) ||
               (_powerRippleValid && (_powerRippleMv >= _powerMaxRippleMv))) {
        nextState = PowerHealthState::Warning;
        nextLabel = QStringLiteral("Warning");
        if (_powerRippleValid && (_powerRippleMv >= _powerMaxRippleMv)) {
            nextDetail = tr("Ripple %1 mV exceeds %2 mV threshold")
                             .arg(_powerRippleMv, 0, 'f', 0)
                             .arg(_powerMaxRippleMv, 0, 'f', 0);
        } else {
            nextDetail = tr("Pack %1 V outside normal window (%2–%3 V)")
                             .arg(_batteryVoltageV, 0, 'f', 2)
                             .arg(_powerWarnLowV, 0, 'f', 2)
                             .arg(_powerWarnHighV, 0, 'f', 2);
        }
    } else {
        nextState = PowerHealthState::Normal;
        nextLabel = QStringLiteral("Normal");
        nextDetail = tr("Pack %1 V within normal window (%2–%3 V)")
                         .arg(_batteryVoltageV, 0, 'f', 2)
                         .arg(_powerWarnLowV, 0, 'f', 2)
                         .arg(_powerWarnHighV, 0, 'f', 2);
    }

    bool changed = false;
    if (_powerHealthState != nextState) {
        _powerHealthState = nextState;
        changed = true;
    }
    changed |= setTelemetryString(_powerHealthLabel, nextLabel);
    changed |= setTelemetryString(_powerHealthDetail, nextDetail);
    return changed;
}

bool VEGATelemetryModel::_handleVfrHud(const mavlink_message_t& message)
{
    mavlink_vfr_hud_t hud{};
    mavlink_msg_vfr_hud_decode(&message, &hud);

    bool changed = false;
    const bool finiteAirspeed = std::isfinite(hud.airspeed);
    changed |= setTelemetryBool(_airspeedValid, finiteAirspeed);
    if (finiteAirspeed) {
        changed |= setTelemetryDouble(_airspeedMs, static_cast<double>(hud.airspeed));
    }
    return changed;
}

void VEGATelemetryModel::_markTelemetryFresh()
{
    _lastTelemetryTimer.restart();
    if (_telemetryStale) {
        _telemetryStale = false;
        emit telemetryChanged();
    }
}

void VEGATelemetryModel::_onStaleWatchdogTimeout()
{
    if (!_vehicle || !_linkActive || !_lastTelemetryTimer.isValid()) {
        return;
    }

    bool changed = false;
    if (_rxClock.isValid()) {
        _pruneRxRateWindow(_rxClock.elapsed());
        changed |= setTelemetryDouble(_rxRateHz, static_cast<double>(_rxSampleTimestampsMs.size()));
    }
    if (_lastHeartbeatTimer.isValid()) {
        const qint64 nextHbAge = _lastHeartbeatTimer.elapsed();
        if (_lastHeartbeatAgeMs != nextHbAge) {
            _lastHeartbeatAgeMs = nextHbAge;
            changed = true;
        }
    }

    const bool nowStale = (_lastTelemetryTimer.elapsed() >= _staleTimeoutMs);
    const bool transitionedStale = (nowStale && !_telemetryStale);
    changed |= setTelemetryBool(_telemetryStale, nowStale);
    if (transitionedStale) {
        changed |= _clearCachedStreams();
    }

    // Heartbeats must not keep unrelated sensor samples or pre-arm clearance alive.
    const auto expired = [](auto &timers, const auto &key, int timeout) {
        const auto it = timers.find(key);
        if (it == timers.end() || it->elapsed() < timeout) {
            return false;
        }
        timers.erase(it);
        return true;
    };
    const auto streamExpired = [&](uint32_t id) { return expired(_streamTimers, id, _staleTimeoutMs); };
    if (streamExpired(MAVLINK_MSG_ID_SYS_STATUS)) {
        changed |= setTelemetryBool(_sysStatusValid, false);
        _imuHealthy = false;
        _baroHealthy = false;
        changed |= _syncBatteryFromSources();
    }
    if (streamExpired(MAVLINK_MSG_ID_HIGHRES_IMU)) {
        changed |= setTelemetryBool(_imuTelemetryValid, false);
        changed |= setTelemetryBool(_baroTelemetryValid, false);
        changed |= setTelemetryBool(_pressureAltitudeValid, false);
        changed |= setTelemetryBool(_imuTempValid, false);
    }
    if (streamExpired(MAVLINK_MSG_ID_GPS_RAW_INT)) {
        changed |= setTelemetryBool(_gnssTelemetryValid, false);
        changed |= setTelemetryBool(_gnssDetected, false);
        changed |= setTelemetryBool(_gnssFixValid, false);
    }
    if (streamExpired(MAVLINK_MSG_ID_SERVO_OUTPUT_RAW)) {
        _servoOutputs.clear();
        changed |= setTelemetryBool(_servoTelemetryValid, false);
    }
    if (streamExpired(MAVLINK_MSG_ID_ATTITUDE)) {
        changed |= setTelemetryBool(_attitudeValid, false);
    }
    if (streamExpired(MAVLINK_MSG_ID_ATTITUDE_TARGET)) {
        changed |= setTelemetryBool(_attitudeTargetValid, false);
    }
    if (streamExpired(MAVLINK_MSG_ID_SCALED_IMU)) {
        changed |= setTelemetryBool(_scaledImuValid, false);
    }
    if (streamExpired(MAVLINK_MSG_ID_GLOBAL_POSITION_INT)) {
        changed |= setTelemetryBool(_relativeAltValid, false);
    }
    if (streamExpired(MAVLINK_MSG_ID_VFR_HUD)) {
        changed |= setTelemetryBool(_airspeedValid, false);
    }
    if (expired(_metricTimers, QStringLiteral("PREARM_MSK"), _staleTimeoutMs)) {
        _prearmBlockers.clear();
        changed |= setTelemetryBool(_prearmMaskValid, false);
    }
    if (expired(_metricTimers, QStringLiteral("RX_ERR"), 15000)) {
        changed |= setTelemetryInt(_rxErrors, -1);
    }
    if (expired(_metricTimers, QStringLiteral("RX_OVF"), 15000)) {
        changed |= setTelemetryInt(_rxOverflow, -1);
    }
    // The low-priority named diagnostics are transmitted in a longer rotation.
    const auto expireMetric = [&](const QString& name, bool& valid, int timeout = 15000) {
        if (expired(_metricTimers, name, timeout)) {
            changed |= setTelemetryBool(valid, false);
        }
    };
    expireMetric(QStringLiteral("SYS_HLTH"), _sysHealthValid, _staleTimeoutMs);
    expireMetric(QStringLiteral("CPU_PCT"), _cpuPctValid, _staleTimeoutMs);
    expireMetric(QStringLiteral("LOOP_HZ"), _loopHzValid, _staleTimeoutMs);
    expireMetric(QStringLiteral("SD_STATUS"), _sdStatusValid, _staleTimeoutMs);
    expireMetric(QStringLiteral("STOR_SEQ"), _storSeqValid, _staleTimeoutMs);
    expireMetric(QStringLiteral("PWR_RIP"), _powerRippleValid);
    expireMetric(QStringLiteral("CPU_PEAK"), _cpuPeakPctValid);
    expireMetric(QStringLiteral("RAM_PCT"), _ramPctValid);
    expireMetric(QStringLiteral("STK_PEAK"), _stackPeakValid);
    expireMetric(QStringLiteral("TMP_BRD"), _boardTempValid);
    expireMetric(QStringLiteral("TASK_MAX"), _taskMaxValid);
    expireMetric(QStringLiteral("T_IMU"), _taskImuValid);
    expireMetric(QStringLiteral("T_BARO"), _taskBaroValid);
    expireMetric(QStringLiteral("T_MAVRX"), _taskMavRxValid);
    expireMetric(QStringLiteral("T_MAVTX"), _taskMavTxValid);
    changed |= _updatePowerHealthView();
    if (nowStale || (_rcTimer.isValid() && _rcTimer.elapsed() >= 1500)) {
        _rcTimer.invalidate();
        _rcChannels.clear();
        changed |= setTelemetryBool(_rcTelemetryValid, false);
        changed |= setTelemetryInt(_rcRawCount, 0);
        changed |= setTelemetryInt(_rcRssiRaw, 255);
    }
    if (nowStale || (_sbusTimer.isValid() && _sbusTimer.elapsed() >= 1500)) {
        _sbusTimer.invalidate();
        changed |= setTelemetryInt(_sbusState, -1);
    }
    if (changed) {
        emit telemetryChanged();
    }
}

void VEGATelemetryModel::_onVehicleModeOrArmChanged()
{
    if (!_vehicle) {
        return;
    }

    bool changed = false;
    changed |= setTelemetryBool(_armed, _vehicle->armed());
    changed |= setTelemetryString(_flightModeLabel, _vehicle->flightMode());
    if (changed) {
        emit telemetryChanged();
        emit tlogSettingsChanged();
    }
}

void VEGATelemetryModel::_appendCommandHistory(int command, const QString& resultLabel, const QString& detail,
                                               bool isError)
{
    QString cmdName = MissionCommandTree::instance()->friendlyName(static_cast<MAV_CMD>(command));
    if (cmdName.isEmpty()) {
        cmdName = QStringLiteral("MAV_CMD(%1)").arg(command);
    }

    QVariantMap entry;
    entry.insert(QStringLiteral("command"), command);
    entry.insert(QStringLiteral("commandName"), cmdName);
    entry.insert(QStringLiteral("resultLabel"), resultLabel);
    entry.insert(QStringLiteral("detail"), detail);
    entry.insert(QStringLiteral("isError"), isError);
    entry.insert(QStringLiteral("timestamp"), QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")));

    _commandHistory.prepend(entry);
    while (_commandHistory.size() > MAX_COMMAND_HISTORY_ENTRIES) {
        _commandHistory.removeLast();
    }

    emit commandHistoryChanged();
}

void VEGATelemetryModel::_onMavCommandResult(quint32 vehicleId, int targetComponent, int command, int ackResult,
                                             int failureCode)
{
    if (!_vehicle || targetComponent != _vehicle->defaultComponentId()
        || vehicleId != static_cast<quint32>(_vehicle->id())) {
        return;
    }

    QString resultLabel;
    QString detail;
    bool isError = true;

    switch (static_cast<VehicleTypes::MavCmdResultFailureCode_t>(failureCode)) {
        case VehicleTypes::MavCmdResultFailureNoResponseToCommand:
            resultLabel = QStringLiteral("Timeout");
            detail = tr("No COMMAND_ACK received before timeout");
            break;
        case VehicleTypes::MavCmdResultFailureDuplicateCommand:
            resultLabel = QStringLiteral("Duplicate");
            detail = tr("Duplicate command already pending in queue");
            ++_unexpectedAckCount;
            break;
        case VehicleTypes::MavCmdResultCommandResultOnly:
        default: {
            const auto mavResult = static_cast<MAV_RESULT>(ackResult);
            resultLabel = QGCMAVLink::mavResultToString(mavResult);
            isError = (mavResult != MAV_RESULT_ACCEPTED);
            detail = isError ? tr("Vehicle returned %1").arg(resultLabel) : tr("Command accepted by vehicle");
            break;
        }
    }

    _appendCommandHistory(command, resultLabel, detail, isError);
}

void VEGATelemetryModel::_onMissionItemsAvailable(bool removeAllRequested)
{
    Q_UNUSED(removeAllRequested);
    // PlanManager also emits this signal after discarding a failed read's partial list.
    if (!_linkActive || !_missionLastError.isEmpty()) {
        return;
    }
    MissionManager* const missionMgr = _vehicle ? _vehicle->missionManager() : nullptr;
    _missionItemCount = missionMgr ? static_cast<int>(missionMgr->missionItems().count()) : 0;
    _missionSyncStatus =
        (_missionItemCount == 1) ? tr("Synced (1 item)") : tr("Synced (%1 items)").arg(_missionItemCount);
    emit missionStatusChanged();
}

void VEGATelemetryModel::_onMissionError(int errorCode, const QString& errorMsg)
{
    Q_UNUSED(errorCode);
    if (!_linkActive) {
        return;
    }
    _missionLastError = errorMsg.isEmpty() ? tr("Mission transfer failed.") : errorMsg;
    _missionSyncStatus = tr("Transfer Error");
    emit missionStatusChanged();
}

void VEGATelemetryModel::_onMissionInProgressChanged(bool inProgress)
{
    if (_linkActive && inProgress) {
        _missionLastError.clear();
        _missionSyncStatus = tr("In Progress");
        emit missionStatusChanged();
    }
}
