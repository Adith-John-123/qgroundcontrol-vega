#pragma once

#include "BaseClasses/VehicleTestManualConnect.h"

/// Tests for VEGA ARIES firmware identification, 168-parameter metadata/MockLink consistency,
/// scoped float-encoded Int32 wire codec, parameter lifecycle/fault handling, Phase 4 arming/motors/
/// tuning/MicroSD logs/VBL2 flasher, and frame configuration.
class VEGAPluginTest : public VehicleTestManualConnect
{
    Q_OBJECT

public:
    VEGAPluginTest() = default;

private slots:
    void _testCustomVersionDetection();
    void _testGenericAutopilotNotHijacked();
    void _testVegaAriesIdentificationAndCapabilities();
    void _testParameterMetadataAndMockLinkConsistency();
    void _testWireEncodingAndDecoding();
    void _testParameterReadLifecycleAndFaults();
    void _testParameterWriteValidationRejectionTimeoutAndReboot();
    void _testVegaTelemetryAndBatteryFromSysStatus();
    void _testVegaSensorParamsValidationAndRejection();
    void _testVegaUnsupportedCommandsAndFaultStates();
    void _testVegaFlightModesReadinessAndCapabilities();
    void _testVegaDashboardTelemetryStalenessAndGnss();
    void _testVegaReliabilityAndMissionProtocol();
    void _testVegaSessionAnalytics();
    void _testVegaDiagnosticsAndEventTimeline();
    void _testVegaTelemetryLogAnalysis();
    void _testVegaPhase1TruthAndValidation();
    void _testVegaPhase2PersistenceImportExportAndRotation();
    void _testVegaPhase3CalibrationRadioPowerModesSafety();
    void _testVegaPhase4MotorsArmingTuningLogsAndFlasher();
    void _testFlightOpsSentinelAndFreshnessGuards();
    void _testSummaryTelemetryAndPrearmGuards();
};
