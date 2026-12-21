#pragma once

#include "VehicleConfigUITestBase.h"

/// UI integration tests covering the 11 VEGA ARIES setup sections, Phase 2
/// parameter browser/filtering/validation/retry flows, confirmed RAM-only
/// frame configuration, and stock fallback for non-VEGA generic autopilots.
class VEGAVehicleConfigUITest : public VehicleConfigUITestBase
{
    Q_OBJECT

public:
    VEGAVehicleConfigUITest() = default;

private slots:
    void _testVegaConfigAllSections();
    void _testGenericVehicleUsesStockConfigView();
    void _testVegaParameterBrowserAndFiltering();
    void _testVegaFrameConfigurationUI();
    void _testVegaPhase3PagesAndControls();
    void _testVegaPhase4FlightOpsAndPlanViewUI();
    void _testVegaFlightOpsCommandGatesUI();
    void _testVegaSummaryAuditAndLayoutsUI();
    void _testVegaPhase5FlightIntelligenceUI();
};
