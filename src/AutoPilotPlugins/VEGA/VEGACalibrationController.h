#pragma once

#include <array>

#include <QtCore/QLoggingCategory>
#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QString>
#include <QtCore/QVariantList>
#include <QtQmlIntegration/QtQmlIntegration>

#include "MAVLinkMessageType.h"

class VEGAParameterController;
class VEGATelemetryModel;
class Vehicle;

Q_DECLARE_LOGGING_CATEGORY(VEGACalibrationControllerLog)

/// State machine and command coordinator for VEGA ARIES Phase 3 sensor, level, radio, and ADC divider calibrations.
class VEGACalibrationController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("")

    Q_PROPERTY(bool active READ active NOTIFY stateChanged)
    Q_PROPERTY(int calType READ calType NOTIFY stateChanged)
    Q_PROPERTY(int phaseState READ phaseState NOTIFY stateChanged)
    Q_PROPERTY(int progressPct READ progressPct NOTIFY stateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY stateChanged)
    Q_PROPERTY(QString instructionText READ instructionText NOTIFY stateChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY stateChanged)
    Q_PROPERTY(int accelStep READ accelStep NOTIFY stateChanged)
    Q_PROPERTY(QVariantList accelStepsDone READ accelStepsDone NOTIFY stateChanged)
    Q_PROPERTY(bool stillnessOk READ stillnessOk NOTIFY liveStateChanged)
    Q_PROPERTY(double gyroNormRadS READ gyroNormRadS NOTIFY liveStateChanged)
    Q_PROPERTY(bool canStart READ canStart NOTIFY liveStateChanged)

    Q_PROPERTY(QVariantList radioMinUs READ radioMinUs NOTIFY radioCaptureChanged)
    Q_PROPERTY(QVariantList radioMaxUs READ radioMaxUs NOTIFY radioCaptureChanged)
    Q_PROPERTY(QVariantList radioTrimUs READ radioTrimUs NOTIFY radioCaptureChanged)
    Q_PROPERTY(bool radioRangeValid READ radioRangeValid NOTIFY radioCaptureChanged)
    Q_PROPERTY(bool rcMapUnique READ rcMapUnique NOTIFY liveStateChanged)

public:
    enum CalType
    {
        CalNone = 0,
        CalGyro,
        CalBaro,
        CalAccel,
        CalLevel,
        CalRadio,
    };
    Q_ENUM(CalType)

    enum PhaseState
    {
        Idle = 0,
        Running,
        WaitingForStep,
        Completed,
        Failed,
        Cancelled,
    };
    Q_ENUM(PhaseState)

    explicit VEGACalibrationController(Vehicle* vehicle, VEGATelemetryModel* telemetry,
                                       VEGAParameterController* paramController, QObject* parent = nullptr);
    ~VEGACalibrationController() override;

    bool active() const { return _active; }

    int calType() const { return _calType; }

    int phaseState() const { return _phaseState; }

    int progressPct() const { return _progressPct; }

    QString statusText() const { return _statusText; }

    QString instructionText() const { return _instructionText; }

    QString errorText() const { return _errorText; }

    int accelStep() const { return _accelStep; }

    QVariantList accelStepsDone() const;

    bool stillnessOk() const { return _stillnessOk; }

    double gyroNormRadS() const { return _gyroNormRadS; }

    bool canStart() const;

    QVariantList radioMinUs() const;
    QVariantList radioMaxUs() const;
    QVariantList radioTrimUs() const;
    bool radioRangeValid() const;
    bool rcMapUnique() const;

    Q_INVOKABLE bool startGyroCalibration();
    Q_INVOKABLE bool startBaroCalibration();
    Q_INVOKABLE bool startAccelCalibration();
    Q_INVOKABLE bool confirmAccelPosition();
    Q_INVOKABLE bool startLevelHorizon();
    Q_INVOKABLE bool startRadioCalibration();
    Q_INVOKABLE bool captureRadioTrimAndFinish();
    Q_INVOKABLE void cancelCalibration();

    Q_INVOKABLE int previewVoltageDividerFullScaleMv(double measuredVoltageV) const;
    Q_INVOKABLE bool applyVoltageDividerTrim(double measuredVoltageV);

signals:
    void stateChanged();
    void liveStateChanged();
    void radioCaptureChanged();

private slots:
    void _onMavlinkMessageReceived(const mavlink_message_t& message);
    void _onTelemetryChanged();
    void _onArmedChanged();
    void _onLinkChanged();

private:
    bool _beginPreflightGuard(const QString& actionName);
    bool _sendPreflightCalCommand(float p1, float p2, float p3, float p4, float p5, float p6 = 0.0f, float p7 = 0.0f);
    void _finishWithState(PhaseState endState, const QString& statusMsg, const QString& errorMsg = QString(),
                          bool refreshParams = false);
    void _updateAccelPromptFromText(const QString& text);
    void _sampleRadioChannels();
    [[nodiscard]] bool _isLinkConnected() const;

    QPointer<Vehicle> _vehicle;
    QPointer<VEGATelemetryModel> _telemetry;
    QPointer<VEGAParameterController> _paramController;

    bool _active = false;
    int _calType = CalNone;
    int _phaseState = Idle;
    int _progressPct = 0;
    bool _staleCancelAckPending = false;
    QString _statusText;
    QString _instructionText;
    QString _errorText;
    int _accelStep = 0;
    int _pendingAccelPos = 0;
    std::array<bool, 6> _accelStepsDone{};
    bool _stillnessOk = false;
    double _gyroNormRadS = 0.0;

    std::array<int, 4> _radioMinUs = {2200, 2200, 2200, 2200};
    std::array<int, 4> _radioMaxUs = {800, 800, 800, 800};
    std::array<int, 4> _radioTrimUs = {1500, 1500, 1500, 1500};
};
