#pragma once

#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QString>
#include <QtQmlIntegration/QtQmlIntegration>

#include "MAVLinkMessageType.h"

class VEGAParameterController;
class VEGATelemetryModel;
class Vehicle;

/// Safety-interlocked motor test controller for VEGA ARIES quadrotors.
/// Enforces a strict triple interlock (propellers-off confirmation, disarmed vehicle, and active
/// MOTOR_ENABLE/PWM_OPERATIONAL) and automatically resets the session confirmation on page exit,
/// link transitions, or vehicle arming.
class VEGAMotorController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("")

    Q_PROPERTY(bool propConfirmed READ propConfirmed WRITE setPropConfirmed NOTIFY stateChanged)
    Q_PROPERTY(bool motorEnable READ motorEnable NOTIFY stateChanged)
    Q_PROPERTY(bool pwmOperational READ pwmOperational NOTIFY stateChanged)
    Q_PROPERTY(int maxTestPercent READ maxTestPercent NOTIFY stateChanged)
    Q_PROPERTY(int testPercent READ testPercent WRITE setTestPercent NOTIFY stateChanged)
    Q_PROPERTY(int testSeconds READ testSeconds WRITE setTestSeconds NOTIFY stateChanged)
    Q_PROPERTY(bool armed READ armed NOTIFY stateChanged)
    Q_PROPERTY(bool linkActive READ linkActive NOTIFY stateChanged)
    Q_PROPERTY(bool canTestMotors READ canTestMotors NOTIFY stateChanged)
    Q_PROPERTY(bool testInProgress READ testInProgress NOTIFY stateChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY stateChanged)

public:
    explicit VEGAMotorController(Vehicle* vehicle, VEGATelemetryModel* telemetry,
                                 VEGAParameterController* paramController, QObject* parent = nullptr);
    ~VEGAMotorController() override;

    bool propConfirmed() const { return _propConfirmed; }

    bool motorEnable() const;
    bool pwmOperational() const;
    int maxTestPercent() const;

    int testPercent() const { return _testPercent; }

    int testSeconds() const { return _testSeconds; }

    bool armed() const;
    bool linkActive() const;
    bool canTestMotors() const;

    bool testInProgress() const { return _testInProgress; }

    QString statusMessage() const { return _statusMessage; }

    void setPropConfirmed(bool confirmed);
    void setTestPercent(int percent);
    void setTestSeconds(int seconds);

    Q_INVOKABLE void onPageActivated();
    Q_INVOKABLE void onPageDeactivated();
    Q_INVOKABLE bool runMotorTest(int motorIndex1To4);
    Q_INVOKABLE bool runSequenceTest();
    Q_INVOKABLE void stopAllMotors();

signals:
    void stateChanged();

private slots:
    void _onTelemetryChanged();
    void _onArmedChanged(bool armed);
    void _onParamsChanged();
    void _onMavCommandResult(quint32 vehicleId, int targetComponent, int command, int ackResult, int failureCode);

private:
    bool _dispatchMotorTestCommand(int motor, int percent, int seconds, int motorCount, int order,
                                   const QString& label);
    void _resetConfirmation(const QString& reason = QString());

    QPointer<Vehicle> _vehicle;
    QPointer<VEGATelemetryModel> _telemetry;
    QPointer<VEGAParameterController> _paramController;

    bool _propConfirmed = false;
    int _testPercent = 10;
    int _testSeconds = 2;
    bool _testInProgress = false;
    bool _lastLinkActive = false;
    QString _statusMessage;
};
