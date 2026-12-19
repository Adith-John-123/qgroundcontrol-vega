#pragma once

#include <QtCore/QVariantList>
#include <QtQmlIntegration/QtQmlIntegration>

#include "AutoPilotPlugin.h"

class VEGACalibrationController;
class VEGACapabilityModel;
class VEGADiagnosticsModel;
class VEGAFlasherController;
class VEGAMotorController;
class VEGAOnboardLogController;
class VEGAParameterController;
class VEGASessionAnalytics;
class VEGATelemetryLogAnalyzer;
class VEGATelemetryModel;
class VEGATuningController;

/// AutoPilotPlugin for confirmed VEGA ARIES vehicles.
/// Exposes the centralized capability model, live telemetry model, parameter lifecycle controller, and all VEGA
/// sections.
class VEGAAutoPilotPlugin : public AutoPilotPlugin
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("")
    Q_MOC_INCLUDE("VEGACalibrationController.h")
    Q_MOC_INCLUDE("VEGACapabilityModel.h")
    Q_MOC_INCLUDE("VEGADiagnosticsModel.h")
    Q_MOC_INCLUDE("VEGAFlasherController.h")
    Q_MOC_INCLUDE("VEGAMotorController.h")
    Q_MOC_INCLUDE("VEGAOnboardLogController.h")
    Q_MOC_INCLUDE("VEGAParameterController.h")
    Q_MOC_INCLUDE("VEGASessionAnalytics.h")
    Q_MOC_INCLUDE("VEGATelemetryLogAnalyzer.h")
    Q_MOC_INCLUDE("VEGATelemetryModel.h")
    Q_MOC_INCLUDE("VEGATuningController.h")

    Q_PROPERTY(VEGACapabilityModel* capabilities READ capabilities CONSTANT)
    Q_PROPERTY(VEGAParameterController* parameterController READ parameterController CONSTANT)
    Q_PROPERTY(VEGACalibrationController* calibrationController READ calibrationController CONSTANT)
    Q_PROPERTY(VEGAMotorController* motorController READ motorController CONSTANT)
    Q_PROPERTY(VEGATuningController* tuningController READ tuningController CONSTANT)
    Q_PROPERTY(VEGAOnboardLogController* onboardLogController READ onboardLogController CONSTANT)
    Q_PROPERTY(VEGAFlasherController* flasherController READ flasherController CONSTANT)
    Q_PROPERTY(VEGATelemetryModel* telemetry READ telemetry CONSTANT)
    Q_PROPERTY(VEGASessionAnalytics* analytics READ analytics CONSTANT)
    Q_PROPERTY(VEGADiagnosticsModel* diagnostics READ diagnostics CONSTANT)
    Q_PROPERTY(VEGATelemetryLogAnalyzer* logAnalyzer READ logAnalyzer CONSTANT)

public:
    explicit VEGAAutoPilotPlugin(Vehicle* vehicle, QObject* parent = nullptr);
    ~VEGAAutoPilotPlugin() override;

    VEGACapabilityModel* capabilities() const { return _capabilities; }

    VEGAParameterController* parameterController() const { return _parameterController; }

    VEGACalibrationController* calibrationController() const { return _calibrationController; }

    VEGAMotorController* motorController() const { return _motorController; }

    VEGATuningController* tuningController() const { return _tuningController; }

    VEGAOnboardLogController* onboardLogController() const { return _onboardLogController; }

    VEGAFlasherController* flasherController() const { return _flasherController; }

    VEGATelemetryModel* telemetry() const { return _telemetry; }

    VEGASessionAnalytics* analytics() const { return _analytics; }

    VEGADiagnosticsModel* diagnostics() const { return _diagnostics; }

    VEGATelemetryLogAnalyzer* logAnalyzer() const { return _logAnalyzer; }

    const QVariantList& vehicleComponents() final;
    QString prerequisiteSetup(VehicleComponent* component) const final;

private:
    VEGACapabilityModel* _capabilities = nullptr;
    VEGAParameterController* _parameterController = nullptr;
    VEGACalibrationController* _calibrationController = nullptr;
    VEGAMotorController* _motorController = nullptr;
    VEGATuningController* _tuningController = nullptr;
    VEGAOnboardLogController* _onboardLogController = nullptr;
    VEGAFlasherController* _flasherController = nullptr;
    VEGATelemetryModel* _telemetry = nullptr;
    VEGASessionAnalytics* _analytics = nullptr;
    VEGADiagnosticsModel* _diagnostics = nullptr;
    VEGATelemetryLogAnalyzer* _logAnalyzer = nullptr;
    QVariantList _components;
};
