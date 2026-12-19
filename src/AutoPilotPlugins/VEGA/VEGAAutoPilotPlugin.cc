#include "VEGAAutoPilotPlugin.h"

#include <array>

#include "QGCLoggingCategory.h"
#include "VEGACalibrationController.h"
#include "VEGACapabilityModel.h"
#include "VEGADiagnosticsModel.h"
#include "VEGAFlasherController.h"
#include "VEGAMotorController.h"
#include "VEGAOnboardLogController.h"
#include "VEGAParameterController.h"
#include "VEGASessionAnalytics.h"
#include "VEGATelemetryLogAnalyzer.h"
#include "VEGATelemetryModel.h"
#include "VEGATuningController.h"
#include "VEGAVehicleComponent.h"
#include "Vehicle.h"

QGC_LOGGING_CATEGORY(VEGAAutoPilotPluginLog, "AutoPilotPlugins.VEGA.VEGAAutoPilotPlugin")

VEGAAutoPilotPlugin::VEGAAutoPilotPlugin(Vehicle* vehicle, QObject* parent)
    : AutoPilotPlugin(vehicle, parent)
    , _capabilities(new VEGACapabilityModel(vehicle, this))
    , _parameterController(new VEGAParameterController(vehicle, this))
    , _telemetry(new VEGATelemetryModel(vehicle, this))
    , _analytics(new VEGASessionAnalytics(_telemetry, this))
    , _diagnostics(new VEGADiagnosticsModel(_telemetry, this))
    , _logAnalyzer(new VEGATelemetryLogAnalyzer(this))
{
    _calibrationController = new VEGACalibrationController(vehicle, _telemetry, _parameterController, this);
    _motorController = new VEGAMotorController(vehicle, _telemetry, _parameterController, this);
    _tuningController = new VEGATuningController(vehicle, _telemetry, _parameterController, this);
    _onboardLogController = new VEGAOnboardLogController(vehicle, _telemetry, this);
    _flasherController = new VEGAFlasherController(vehicle, _telemetry, this);
    qCDebug(VEGAAutoPilotPluginLog) << this;
}

VEGAAutoPilotPlugin::~VEGAAutoPilotPlugin()
{
    qCDebug(VEGAAutoPilotPluginLog) << this;
}

const QVariantList& VEGAAutoPilotPlugin::vehicleComponents()
{
    if (_components.isEmpty() && _vehicle) {
        static constexpr std::array<VEGAVehicleComponent::Section, 8> kSections = {
            VEGAVehicleComponent::Section::Frame,       VEGAVehicleComponent::Section::Radio,
            VEGAVehicleComponent::Section::FlightModes, VEGAVehicleComponent::Section::Sensors,
            VEGAVehicleComponent::Section::Power,       VEGAVehicleComponent::Section::Motors,
            VEGAVehicleComponent::Section::Safety,      VEGAVehicleComponent::Section::Tuning,
        };

        for (const VEGAVehicleComponent::Section section : kSections) {
            auto* const component = new VEGAVehicleComponent(section, _vehicle, this, this);
            component->setupTriggerSignals();
            _components.append(QVariant::fromValue(qobject_cast<VehicleComponent*>(component)));
        }
    }

    return _components;
}

QString VEGAAutoPilotPlugin::prerequisiteSetup(VehicleComponent* component) const
{
    Q_UNUSED(component);
    return {};
}
