#pragma once

#include <deque>

#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QString>
#include <QtCore/QVariantList>
#include <QtQmlIntegration/QtQmlIntegration>

class VEGAParameterController;
class VEGATelemetryModel;
class Vehicle;

/// PID/Rate/Angle/Filter tuning controller for VEGA ARIES.
/// Commits parameter edits only on explicit release/Apply/Enter, tracks a reversible Undo stack,
/// and manages the on-demand MAVLink ATTITUDE_TARGET (#83) step-response telemetry stream.
class VEGATuningController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("")

    Q_PROPERTY(bool pidSupported READ pidSupported NOTIFY stateChanged)
    Q_PROPERTY(bool streamRequested READ streamRequested NOTIFY stateChanged)
    Q_PROPERTY(bool streamSupported READ streamSupported NOTIFY stateChanged)
    Q_PROPERTY(bool setpointActive READ setpointActive NOTIFY stateChanged)
    Q_PROPERTY(QString streamStatusLabel READ streamStatusLabel NOTIFY stateChanged)
    Q_PROPERTY(int activeAxis READ activeAxis WRITE setActiveAxis NOTIFY plotChanged)
    Q_PROPERTY(int sampleCount READ sampleCount NOTIFY plotChanged)
    Q_PROPERTY(QVariantList plotPoints READ plotPoints NOTIFY plotChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY stateChanged)
    Q_PROPERTY(QString lastUndoDescription READ lastUndoDescription NOTIFY stateChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY stateChanged)

public:
    static constexpr int MAX_PLOT_POINTS = 200;

    explicit VEGATuningController(Vehicle* vehicle, VEGATelemetryModel* telemetry,
                                  VEGAParameterController* paramController, QObject* parent = nullptr);
    ~VEGATuningController() override;

    bool pidSupported() const;

    bool streamRequested() const { return _streamRequested; }

    bool streamSupported() const { return _streamSupported; }

    bool setpointActive() const;
    QString streamStatusLabel() const;

    int activeAxis() const { return _activeAxis; }

    int sampleCount() const { return static_cast<int>(_samples.size()); }

    QVariantList plotPoints() const;

    bool canUndo() const { return !_undoStack.isEmpty(); }

    QString lastUndoDescription() const;

    QString statusMessage() const { return _statusMessage; }

    void setActiveAxis(int axis);

    Q_INVOKABLE void onPageActivated();
    Q_INVOKABLE void onPageDeactivated();
    Q_INVOKABLE bool commitParameter(const QString& name, int value);
    Q_INVOKABLE bool undoLastTune();
    Q_INVOKABLE void clearPlot();

signals:
    void stateChanged();
    void plotChanged();

private slots:
    void _onRateSampleArrived();
    void _onTelemetryChanged();
    void _onParamsChanged();
    void _onMavCommandResult(quint32 vehicleId, int targetComponent, int command, int ackResult, int failureCode);

private:
    struct UndoItem
    {
        QString name;
        int previousValue = 0;
        int appliedValue = 0;
    };

    struct RateSample
    {
        quint64 seq = 0;
        double spRoll = 0.0;
        double measRoll = 0.0;
        double spPitch = 0.0;
        double measPitch = 0.0;
        double spYaw = 0.0;
        double measYaw = 0.0;
        bool hasSetpoint = false;
    };

    void _sendStreamIntervalCommand(int32_t intervalUs);

    QPointer<Vehicle> _vehicle;
    QPointer<VEGATelemetryModel> _telemetry;
    QPointer<VEGAParameterController> _paramController;

    bool _pageActive = false;
    bool _streamRequested = false;
    bool _streamSupported = true;
    int _activeAxis = 0;
    quint64 _nextSeq = 1;
    std::deque<RateSample> _samples;
    QList<UndoItem> _undoStack;
    QString _statusMessage;
};
