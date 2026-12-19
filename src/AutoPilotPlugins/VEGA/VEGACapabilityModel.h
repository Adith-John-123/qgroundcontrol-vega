#pragma once

#include <QtCore/QHash>
#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QString>
#include <QtCore/QVariant>
#include <QtQmlIntegration/QtQmlIntegration>

#include "MAVLinkMessageType.h"

class BatteryFactGroup;
class Fact;
class Vehicle;

/// Centralized, evidence-based capability and subsystem status model for VEGA ARIES vehicles.
/// Derives all states from genuine MAVLink messages, capability bits, SYS_STATUS flags, and Parameters.
class VEGACapabilityModel : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("")
    Q_MOC_INCLUDE("Fact.h")

    // Identity & Link
    Q_PROPERTY(CapabilityState connectionState READ connectionState NOTIFY capabilitiesChanged)
    Q_PROPERTY(QString connectionDetail READ connectionDetail NOTIFY capabilitiesChanged)
    Q_PROPERTY(CapabilityState firmwareIdentityState READ firmwareIdentityState NOTIFY capabilitiesChanged)
    Q_PROPERTY(QString firmwareIdentityString READ firmwareIdentityString NOTIFY capabilitiesChanged)
    Q_PROPERTY(QString firmwareVersionString READ firmwareVersionString NOTIFY capabilitiesChanged)
    Q_PROPERTY(QString autopilotTypeLabel READ autopilotTypeLabel CONSTANT)
    Q_PROPERTY(QString vehicleTypeLabel READ vehicleTypeLabel CONSTANT)
    Q_PROPERTY(QString mavlinkCapabilitiesSummary READ mavlinkCapabilitiesSummary NOTIFY capabilitiesChanged)

    // Parameters & Frame Configuration
    Q_PROPERTY(CapabilityState parametersState READ parametersState NOTIFY capabilitiesChanged)
    Q_PROPERTY(QString parametersDetail READ parametersDetail NOTIFY capabilitiesChanged)
    Q_PROPERTY(int parameterCount READ parameterCount NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool parametersVolatile READ parametersVolatile NOTIFY capabilitiesChanged)

    Q_PROPERTY(CapabilityState frameParamState READ frameParamState NOTIFY capabilitiesChanged)
    Q_PROPERTY(CapabilityState frameOperationalState READ frameOperationalState NOTIFY capabilitiesChanged)
    Q_PROPERTY(int frameClassValue READ frameClassValue NOTIFY capabilitiesChanged)
    Q_PROPERTY(QString frameClassLabel READ frameClassLabel NOTIFY capabilitiesChanged)
    Q_PROPERTY(int frameTypeValue READ frameTypeValue NOTIFY capabilitiesChanged)
    Q_PROPERTY(QString frameTypeLabel READ frameTypeLabel NOTIFY capabilitiesChanged)
    Q_PROPERTY(int brdRotValue READ brdRotValue NOTIFY capabilitiesChanged)
    Q_PROPERTY(QString brdRotLabel READ brdRotLabel NOTIFY capabilitiesChanged)
    Q_PROPERTY(int storSeq READ storSeq NOTIFY capabilitiesChanged)
    Q_PROPERTY(QString frameDetail READ frameDetail NOTIFY capabilitiesChanged)

    // Sensors
    Q_PROPERTY(CapabilityState imuState READ imuState NOTIFY capabilitiesChanged)
    Q_PROPERTY(QString imuDetail READ imuDetail NOTIFY capabilitiesChanged)
    Q_PROPERTY(CapabilityState baroState READ baroState NOTIFY capabilitiesChanged)
    Q_PROPERTY(QString baroDetail READ baroDetail NOTIFY capabilitiesChanged)
    Q_PROPERTY(CapabilityState gnssState READ gnssState NOTIFY capabilitiesChanged)
    Q_PROPERTY(QString gnssDetail READ gnssDetail NOTIFY capabilitiesChanged)
    Q_PROPERTY(QString gnssFixLabel READ gnssFixLabel NOTIFY capabilitiesChanged)
    Q_PROPERTY(int gnssSatelliteCount READ gnssSatelliteCount NOTIFY capabilitiesChanged)
    Q_PROPERTY(CapabilityState magState READ magState NOTIFY capabilitiesChanged)
    Q_PROPERTY(QString magDetail READ magDetail NOTIFY capabilitiesChanged)

    // Power / Battery
    Q_PROPERTY(CapabilityState batteryState READ batteryState NOTIFY capabilitiesChanged)
    Q_PROPERTY(QString batteryDetail READ batteryDetail NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool batteryVoltageKnown READ batteryVoltageKnown NOTIFY capabilitiesChanged)
    Q_PROPERTY(double batteryVoltageV READ batteryVoltageV NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool batteryCurrentKnown READ batteryCurrentKnown NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool batteryPercentKnown READ batteryPercentKnown NOTIFY capabilitiesChanged)

    // RC, Modes, Actuators, Safety, Mission, Tuning, Health
    Q_PROPERTY(CapabilityState rcState READ rcState NOTIFY capabilitiesChanged)
    Q_PROPERTY(QString rcDetail READ rcDetail NOTIFY capabilitiesChanged)
    Q_PROPERTY(QString rcTelemetryPortDetail READ rcTelemetryPortDetail NOTIFY capabilitiesChanged)
    Q_PROPERTY(int rcChannelCount READ rcChannelCount NOTIFY capabilitiesChanged)
    Q_PROPERTY(CapabilityState flightModesState READ flightModesState NOTIFY capabilitiesChanged)
    Q_PROPERTY(QString flightModesDetail READ flightModesDetail NOTIFY capabilitiesChanged)
    Q_PROPERTY(QString currentFlightModeLabel READ currentFlightModeLabel NOTIFY capabilitiesChanged)
    Q_PROPERTY(CapabilityState motorOutputState READ motorOutputState NOTIFY capabilitiesChanged)
    Q_PROPERTY(QString motorOutputDetail READ motorOutputDetail NOTIFY capabilitiesChanged)
    Q_PROPERTY(CapabilityState armingState READ armingState NOTIFY capabilitiesChanged)
    Q_PROPERTY(QString armingDetail READ armingDetail NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool prearmCheckBlocked READ prearmCheckBlocked NOTIFY capabilitiesChanged)
    Q_PROPERTY(CapabilityState sysHealthState READ sysHealthState NOTIFY capabilitiesChanged)
    Q_PROPERTY(QString sysHealthDetail READ sysHealthDetail NOTIFY capabilitiesChanged)
    Q_PROPERTY(CapabilityState missionState READ missionState NOTIFY capabilitiesChanged)
    Q_PROPERTY(QString missionDetail READ missionDetail NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool missionFenceSupported READ missionFenceSupported NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool flightTerminationSupported READ flightTerminationSupported NOTIFY capabilitiesChanged)
    Q_PROPERTY(CapabilityState tuningState READ tuningState NOTIFY capabilitiesChanged)
    Q_PROPERTY(QString tuningDetail READ tuningDetail NOTIFY capabilitiesChanged)

public:
    enum class CapabilityState
    {
        Available = 0,
        Connected,
        Supported,
        Unsupported,
        NotDetected,
        Unknown,
        NotYetVerified,
    };
    Q_ENUM(CapabilityState)

    explicit VEGACapabilityModel(Vehicle* vehicle, QObject* parent = nullptr);
    ~VEGACapabilityModel() override;

    Q_INVOKABLE static QString stateLabel(CapabilityState state);

    CapabilityState connectionState() const { return _connectionState; }

    QString connectionDetail() const { return _connectionDetail; }

    CapabilityState firmwareIdentityState() const { return _firmwareIdentityState; }

    QString firmwareIdentityString() const { return _firmwareIdentityString; }

    QString firmwareVersionString() const { return _firmwareVersionString; }

    QString autopilotTypeLabel() const;
    QString vehicleTypeLabel() const;

    QString mavlinkCapabilitiesSummary() const { return _mavlinkCapabilitiesSummary; }

    CapabilityState parametersState() const { return _parametersState; }

    QString parametersDetail() const { return _parametersDetail; }

    int parameterCount() const { return _parameterCount; }

    bool parametersVolatile() const { return _parametersVolatile; }

    CapabilityState frameParamState() const { return _frameParamState; }

    CapabilityState frameOperationalState() const { return _frameOperationalState; }

    int frameClassValue() const { return _frameClassValue; }

    QString frameClassLabel() const { return _frameClassLabel; }

    int frameTypeValue() const { return _frameTypeValue; }

    QString frameTypeLabel() const { return _frameTypeLabel; }

    int brdRotValue() const { return _brdRotValue; }

    QString brdRotLabel() const { return _brdRotLabel; }

    int storSeq() const { return _storSeq; }

    QString frameDetail() const { return _frameDetail; }

    CapabilityState imuState() const { return _imuState; }

    QString imuDetail() const { return _imuDetail; }

    CapabilityState baroState() const { return _baroState; }

    QString baroDetail() const { return _baroDetail; }

    CapabilityState gnssState() const { return _gnssState; }

    QString gnssDetail() const { return _gnssDetail; }

    QString gnssFixLabel() const { return _gnssFixLabel; }

    int gnssSatelliteCount() const { return _gnssSatelliteCount; }

    CapabilityState magState() const { return _magState; }

    QString magDetail() const { return _magDetail; }

    CapabilityState batteryState() const { return _batteryState; }

    QString batteryDetail() const { return _batteryDetail; }

    bool batteryVoltageKnown() const { return _batteryVoltageKnown; }

    double batteryVoltageV() const { return _batteryVoltageV; }

    bool batteryCurrentKnown() const { return _batteryCurrentKnown; }

    bool batteryPercentKnown() const { return _batteryPercentKnown; }

    CapabilityState rcState() const { return _rcState; }

    QString rcDetail() const { return _rcDetail; }

    QString rcTelemetryPortDetail() const { return _rcTelemetryPortDetail; }

    int rcChannelCount() const { return _rcChannelCount; }

    CapabilityState flightModesState() const { return _flightModesState; }

    QString flightModesDetail() const { return _flightModesDetail; }

    QString currentFlightModeLabel() const { return _currentFlightModeLabel; }

    CapabilityState motorOutputState() const { return _motorOutputState; }

    QString motorOutputDetail() const { return _motorOutputDetail; }

    CapabilityState armingState() const { return _armingState; }

    QString armingDetail() const { return _armingDetail; }

    bool prearmCheckBlocked() const { return _prearmCheckBlocked; }

    CapabilityState sysHealthState() const { return _sysHealthState; }

    QString sysHealthDetail() const { return _sysHealthDetail; }

    CapabilityState missionState() const { return _missionState; }

    QString missionDetail() const { return _missionDetail; }

    bool missionFenceSupported() const { return _missionFenceSupported; }

    bool flightTerminationSupported() const { return _flightTerminationSupported; }

    CapabilityState tuningState() const { return _tuningState; }

    QString tuningDetail() const { return _tuningDetail; }

    /// Forces immediate re-evaluation from underlying Vehicle, FactGroups, and ParameterManager.
    void refresh();

signals:
    void capabilitiesChanged();

private slots:
    void _onMavlinkMessageReceived(const mavlink_message_t& message);
    void _onLinkStateChanged();
    void _onParametersReadyChanged(bool ready);
    void _onRcChannelsRawChanged(const QVector<int>& channelValues);
    void _onFactAdded(int componentId, Fact* fact);
    void _onWatchedFactVehicleUpdated(const QVariant& confirmedValue);
    void _onBatteriesChanged();

private:
    void _connectVehicleSignals();
    void _connectWatchedParameter(const QString& name);
    void _recordWatchedFact(Fact* fact, bool updateConfirmed);
    [[nodiscard]] bool _hasConfirmedParam(const QString& name) const;
    [[nodiscard]] int _confirmedParamInt(const QString& name, int fallback = -1) const;
    [[nodiscard]] int _readWatchedParamInt(const QString& name, int fallback = -1) const;
    void _connectPrimaryBattery();
    void _evaluate();

    QPointer<Vehicle> _vehicle;
    QPointer<BatteryFactGroup> _watchedBattery;
    QHash<QString, QVariant> _confirmedWatchedParams;

    bool _sysStatusReceived = false;
    uint16_t _lastSysStatusVoltageMv = UINT16_MAX;
    bool _sysStatusCurrentKnown = false;
    bool _sysStatusPercentKnown = false;
    bool _heartbeatReceived = false;
    uint8_t _heartbeatSystemStatus = 0;
    bool _sysHlthValid = false;
    int _sysHlthCode = -1;
    bool _rcChannelsReceived = false;
    int _lastRcChannelCount = 0;
    bool _liveAutopilotCapabilitiesKnown = false;
    uint64_t _liveAutopilotCapabilityBits = 0;

    CapabilityState _connectionState = CapabilityState::Unknown;
    QString _connectionDetail;
    CapabilityState _firmwareIdentityState = CapabilityState::Unknown;
    QString _firmwareIdentityString;
    QString _firmwareVersionString;
    QString _mavlinkCapabilitiesSummary;

    CapabilityState _parametersState = CapabilityState::Unknown;
    QString _parametersDetail;
    int _parameterCount = 0;
    bool _parametersVolatile = true;

    CapabilityState _frameParamState = CapabilityState::Unknown;
    CapabilityState _frameOperationalState = CapabilityState::NotYetVerified;
    int _frameClassValue = -1;
    QString _frameClassLabel;
    int _frameTypeValue = -1;
    QString _frameTypeLabel;
    int _brdRotValue = 0;
    QString _brdRotLabel;
    int _storSeq = 0;
    QString _frameDetail;

    CapabilityState _imuState = CapabilityState::Unknown;
    QString _imuDetail;
    CapabilityState _baroState = CapabilityState::Unknown;
    QString _baroDetail;
    CapabilityState _gnssState = CapabilityState::Unknown;
    QString _gnssDetail;
    QString _gnssFixLabel;
    int _gnssSatelliteCount = -1;
    CapabilityState _magState = CapabilityState::Unknown;
    QString _magDetail;

    CapabilityState _batteryState = CapabilityState::Unknown;
    QString _batteryDetail;
    bool _batteryVoltageKnown = false;
    double _batteryVoltageV = 0.0;
    bool _batteryCurrentKnown = false;
    bool _batteryPercentKnown = false;

    CapabilityState _rcState = CapabilityState::Unknown;
    QString _rcDetail;
    QString _rcTelemetryPortDetail;
    int _rcChannelCount = 0;
    CapabilityState _flightModesState = CapabilityState::Unsupported;
    QString _flightModesDetail;
    QString _currentFlightModeLabel;
    CapabilityState _motorOutputState = CapabilityState::Unsupported;
    QString _motorOutputDetail;
    CapabilityState _armingState = CapabilityState::Unsupported;
    QString _armingDetail;
    bool _prearmCheckBlocked = false;
    CapabilityState _sysHealthState = CapabilityState::Unknown;
    QString _sysHealthDetail;
    CapabilityState _missionState = CapabilityState::Unknown;
    QString _missionDetail;
    bool _missionFenceSupported = false;
    bool _flightTerminationSupported = false;
    CapabilityState _tuningState = CapabilityState::Unsupported;
    QString _tuningDetail;
};
