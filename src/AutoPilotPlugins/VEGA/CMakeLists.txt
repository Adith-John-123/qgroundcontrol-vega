# ============================================================================
# VEGA AutoPilot Plugin
# VEGA ARIES vehicle setup, capability model, and configuration pages
# ============================================================================

target_sources(
    ${CMAKE_PROJECT_NAME}
    PRIVATE
        VEGAAutoPilotPlugin.cc
        VEGAAutoPilotPlugin.h
        VEGACalibrationController.cc
        VEGACalibrationController.h
        VEGACapabilityModel.cc
        VEGACapabilityModel.h
        VEGADiagnosticsModel.cc
        VEGADiagnosticsModel.h
        VEGAFlasherController.cc
        VEGAFlasherController.h
        VEGAMotorController.cc
        VEGAMotorController.h
        VEGAOnboardLogController.cc
        VEGAOnboardLogController.h
        VEGAParameterController.cc
        VEGAParameterController.h
        VEGASessionAnalytics.cc
        VEGASessionAnalytics.h
        VEGATelemetryLogAnalyzer.cc
        VEGATelemetryLogAnalyzer.h
        VEGATelemetryModel.cc
        VEGATelemetryModel.h
        VEGATuningController.cc
        VEGATuningController.h
        VEGAVehicleComponent.cc
        VEGAVehicleComponent.h
)

target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

qt_add_library(AutoPilotPluginsVEGAModule STATIC)

set_source_files_properties(
    VEGATheme.qml
    PROPERTIES
        QT_QML_SINGLETON_TYPE TRUE
)

qt_add_qml_module(
    AutoPilotPluginsVEGAModule
    URI QGroundControl.AutoPilotPlugins.VEGA
    VERSION 1.0
    RESOURCE_PREFIX /qml
    QML_FILES
        VEGACard.qml
        VEGAFirmwarePage.qml
        VEGAFlightIntelligencePage.qml
        VEGAFlightModesPage.qml
        VEGAFlightOpsPage.qml
        VEGAFramePage.qml
        VEGAKeyValueRow.qml
        VEGAMotorsPage.qml
        VEGAPageHeader.qml
        VEGAPageShell.qml
        VEGAParamRowEditor.qml
        VEGAParametersPage.qml
        VEGAPhaseNoticeBanner.qml
        VEGAPowerPage.qml
        VEGARadioPage.qml
        VEGASafetyPage.qml
        VEGASensorsPage.qml
        VEGAStatusText.qml
        VEGASummaryPage.qml
        VEGATheme.qml
        VEGATuningPage.qml
        VEGAVehicleConfigView.qml
    NO_PLUGIN
)
