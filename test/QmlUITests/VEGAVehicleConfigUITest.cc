#include "VEGAVehicleConfigUITest.h"

#include <algorithm>
#include <cstring>
#include <limits>

#include <QtCore/QDir>
#include <QtCore/QPointer>
#include <QtCore/QRegularExpression>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QSignalSpy>
#include <QtTest/QTest>

#include "AutoPilotPlugin.h"
#include "MAVLinkLib.h"
#include "MockLink.h"
#include "VEGAAutoPilotPlugin.h"
#include "VEGACapabilityModel.h"
#include "VEGADiagnosticsModel.h"
#include "VEGAParameterController.h"
#include "VEGASessionAnalytics.h"
#include "VEGATelemetryLogAnalyzer.h"
#include "VEGATelemetryModel.h"
#include "Vehicle.h"

UT_REGISTER_TEST(VEGAVehicleConfigUITest, TestLabel::Integration)

namespace {

void typeTextIntoWindow(QQuickWindow* window, const QString& text)
{
    for (const QChar c : text) {
        QTest::keyClick(window, c.toLatin1());
    }
}

}  // namespace

void VEGAVehicleConfigUITest::_testVegaConfigAllSections()
{
    runWithMockLink(
        [] { return MockLink::startVegaAriesMockLink(); },
        [&](QPointer<MockLink> /*mockLink*/, Vehicle* vehicle) {
            QVERIFY(vehicle);
            QVERIFY2(vehicle->vegaFirmware(), "VEGA ARIES MockLink was not identified as VEGA");

            const QPointer<QQuickItem> status =
                findVisibleItem(_rootItem, QStringLiteral("mainStatusText"), TestTimeout::mediumMs());
            QVERIFY(status);
            QTRY_VERIFY_WITH_TIMEOUT(
                status && status->property("text").toString().contains(QStringLiteral("Not Ready")),
                TestTimeout::mediumMs());

            navigateToConfigureView();
            if (QTest::currentTestFailed()) {
                return;
            }

            QVERIFY2(findVisibleItem(_rootItem, QStringLiteral("vegaConfig_root"), 3000),
                     "vegaConfig_root not visible for confirmed VEGA ARIES vehicle");

            QQuickItem* const stockSummary = findItem(_rootItem, QStringLiteral("vehicleConfig_summary"));
            QVERIFY2(!stockSummary || !stockSummary->isVisible(),
                     "Stock vehicleConfig_summary should be hidden when VEGA Vehicle Setup is active");

            QPointer<QQuickItem> pageLoader = findVisibleItem(_rootItem, QStringLiteral("vegaConfig_pageLoader"), 3000);
            QVERIFY2(pageLoader, "vegaConfig_pageLoader not found");

            static const QStringList kAllSectionIds = {
                QStringLiteral("summary"),  QStringLiteral("flightOps"), QStringLiteral("intelligence"),
                QStringLiteral("frame"),    QStringLiteral("radio"),     QStringLiteral("flightModes"),
                QStringLiteral("sensors"),  QStringLiteral("power"),     QStringLiteral("motors"),
                QStringLiteral("safety"),   QStringLiteral("tuning"),    QStringLiteral("parameters"),
                QStringLiteral("firmware"),
            };

            const QString captureDir = qEnvironmentVariable("QGC_VEGA_CAPTURE_DIR");
            if (!captureDir.isEmpty()) {
                QVERIFY(QDir().mkpath(captureDir));
            }
            for (const QString& sectionId : kAllSectionIds) {
                const QString navObjName = QStringLiteral("vegaConfig_nav_") + sectionId;
                QQuickItem* const navBtn = findVisibleItem(_rootItem, navObjName, 3000);
                QVERIFY2(navBtn, qPrintable(QStringLiteral("Missing VEGA nav button: %1").arg(navObjName)));

                QVERIFY2(scrollIntoView(navBtn, QStringLiteral("vegaConfig_navFlickable")),
                         qPrintable(QStringLiteral("Failed to scroll VEGA nav button into view: %1").arg(navObjName)));
                QVERIFY2(clickButton(navObjName),
                         qPrintable(QStringLiteral("Failed to click VEGA nav button: %1").arg(navObjName)));

                QTRY_VERIFY2_WITH_TIMEOUT(
                    pageLoader && pageLoader->property("status").toInt() == 1 &&
                        pageLoader->property("item").value<QQuickItem*>() != nullptr,
                    qPrintable(QStringLiteral("VEGA page did not finish loading for section: %1").arg(sectionId)),
                    3000);

                QVERIFY(pageLoader);
                QQuickItem* const pageItem = pageLoader->property("item").value<QQuickItem*>();
                QVERIFY2(pageItem && pageItem->isVisible() && (pageItem->width() > 0.0) && (pageItem->height() > 0.0),
                         qPrintable(QStringLiteral("VEGA page item is hidden or zero-sized: %1").arg(sectionId)));

                if (sectionId == QLatin1String("parameters")) {
                    QVERIFY2(findVisibleItem(_rootItem, QStringLiteral("vegaParams_row_GYRO_BIAS_X_MDPS"), 3000),
                             "VEGA Parameters ListView initial row did not finish incubating");
                }
                if (!captureDir.isEmpty()) {
                    for (const QSize size : {QSize(1366, 768), QSize(1600, 900), QSize(1920, 1080)}) {
                        _window->resize(size);
                        QTRY_COMPARE_WITH_TIMEOUT(_window->size(), size, TestTimeout::mediumMs());
                        QSignalSpy rendered(_window, &QQuickWindow::frameSwapped);
                        _window->update();
                        QVERIFY(rendered.wait(TestTimeout::mediumMs()));
                        const QImage image = _window->grabWindow();
                        QVERIFY(!image.isNull());
                        const QString file = QStringLiteral("%1/%2-%3x%4.png")
                                                 .arg(captureDir, sectionId).arg(size.width()).arg(size.height());
                        QVERIFY2(image.save(file), qPrintable(file));
                    }
                }
            }

            // The rail uses QGC's native SubMenuButton, so hover and keyboard activation must work without
            // VEGA-specific event handling.
            QPointer<QQuickItem> summaryNav =
                findVisibleItem(_rootItem, QStringLiteral("vegaConfig_nav_summary"), 3000);
            QVERIFY2(summaryNav, "Missing VEGA summary navigation button for interaction checks");
            QVERIFY2(scrollIntoView(summaryNav, QStringLiteral("vegaConfig_navFlickable")),
                     "Failed to scroll the VEGA summary navigation button into view");

            const QPointF summaryCenter =
                summaryNav->mapToScene(QPointF(summaryNav->width() / 2, summaryNav->height() / 2));
            QTest::mouseMove(_window, summaryCenter.toPoint());
            QTRY_VERIFY2_WITH_TIMEOUT(summaryNav && summaryNav->property("hovered").toBool(),
                                      "VEGA navigation button did not enter the hover state", 2000);

            QTest::mouseMove(_window, QPoint(_window->width() - 2, 2));
            QTRY_VERIFY2_WITH_TIMEOUT(summaryNav && !summaryNav->property("hovered").toBool(),
                                      "VEGA navigation button did not leave the hover state", 2000);

            QVERIFY(summaryNav);
            summaryNav->forceActiveFocus();
            QTRY_VERIFY2_WITH_TIMEOUT(summaryNav && _window->activeFocusItem() == summaryNav.data(),
                                      "VEGA navigation button did not take keyboard focus", 2000);
            QTest::keyClick(_window, Qt::Key_Space);
            QTRY_VERIFY2_WITH_TIMEOUT(pageLoader && pageLoader->property("item").value<QQuickItem*>() &&
                                          pageLoader->property("item").value<QQuickItem*>()->objectName() ==
                                              QLatin1String("vegaSummary_root"),
                                      "Space did not activate the focused VEGA navigation button", 3000);
        });
}

void VEGAVehicleConfigUITest::_testGenericVehicleUsesStockConfigView()
{
    ignoreLogMessage("ComponentInformation.RequestMetaDataTypeStateMachine", QtWarningMsg,
                     QRegularExpression(QStringLiteral("COMP_METADATA_TYPE_GENERAL : failed to load metadata")));
    runWithMockLink([] { return MockLink::startGenericMockLink(); },
                    [&](QPointer<MockLink> /*mockLink*/, Vehicle* vehicle) {
                        QVERIFY(vehicle);
                        QVERIFY2(!vehicle->vegaFirmware(), "Generic MockLink must not be identified as VEGA");

                        navigateToConfigureView();
                        if (QTest::currentTestFailed()) {
                            return;
                        }

                        QVERIFY2(findVisibleItem(_rootItem, QStringLiteral("vehicleConfig_summary"), 3000),
                                 "Stock vehicleConfig_summary should be visible for non-VEGA generic vehicle");

                        QQuickItem* const vegaRoot = findItem(_rootItem, QStringLiteral("vegaConfig_root"));
                        QVERIFY2(!vegaRoot || !vegaRoot->isVisible(),
                                 "vegaConfig_root must not be active for non-VEGA generic vehicle");
                    });
}

void VEGAVehicleConfigUITest::_testVegaParameterBrowserAndFiltering()
{
    runWithMockLink(
        [] { return MockLink::startVegaAriesMockLink(); },
        [&](QPointer<MockLink> mockLink, Vehicle* vehicle) {
            QVERIFY(vehicle);
            auto* const autoPilot = qobject_cast<VEGAAutoPilotPlugin*>(vehicle->autopilotPlugin());
            QVERIFY(autoPilot);
            VEGAParameterController* const ctrl = autoPilot->parameterController();
            QVERIFY(ctrl);

            QTRY_COMPARE_WITH_TIMEOUT(ctrl->readState(), VEGAParameterController::ReadState::Loaded,
                                      TestTimeout::mediumMs());

            navigateToConfigureView();
            if (QTest::currentTestFailed()) {
                return;
            }

            QQuickItem* const paramsNavBtn =
                findVisibleItem(_rootItem, QStringLiteral("vegaConfig_nav_parameters"), 3000);
            QVERIFY(paramsNavBtn);
            QVERIFY(scrollIntoView(paramsNavBtn, QStringLiteral("vegaConfig_navFlickable")));
            QVERIFY(clickButton(QStringLiteral("vegaConfig_nav_parameters")));
            QVERIFY(findVisibleItem(_rootItem, QStringLiteral("vegaParams_root"), 3000));
            QVERIFY(findVisibleItem(_rootItem, QStringLiteral("vegaParams_ramWarningBanner"), 3000));

            // Confirm all 168 parameters exposed in filtered list initially
            QTRY_COMPARE_WITH_TIMEOUT(ctrl->parameterModel()->rowCount(), 168, 3000);
            QQuickItem* const countLabel = findVisibleItem(_rootItem, QStringLiteral("vegaParams_countLabel"), 3000);
            QVERIFY(countLabel);
            QVERIFY(countLabel->property("text").toString().contains(QStringLiteral("168 of 168")));

            // Search filtering via search bar
            QVERIFY(clickButton(QStringLiteral("vegaParams_searchField")));
            typeTextIntoWindow(_window, QStringLiteral("BARO_POLL_MS"));
            QTRY_COMPARE_WITH_TIMEOUT(ctrl->parameterModel()->rowCount(), 1, 3000);

            // Clear filters restores all 168
            QVERIFY(clickButton(QStringLiteral("vegaParams_clearFiltersButton")));
            QTRY_COMPARE_WITH_TIMEOUT(ctrl->parameterModel()->rowCount(), 168, 3000);

            // Category + Editable filter verification
            ctrl->setCategoryFilter(QStringLiteral("Frame"));
            QTRY_COMPARE_WITH_TIMEOUT(ctrl->parameterModel()->rowCount(), 2, 3000);
            ctrl->setCategoryFilter(QStringLiteral("All"));
            ctrl->setEditableFilter(QStringLiteral("Read-Only"));
            QTRY_COMPARE_WITH_TIMEOUT(ctrl->parameterModel()->rowCount(), 31, 3000);
            QVERIFY(clickButton(QStringLiteral("vegaParams_clearFiltersButton")));
            QTRY_COMPARE_WITH_TIMEOUT(ctrl->parameterModel()->rowCount(), 168, 3000);

            // Read-only parameter detail pane disables editing & apply
            QVERIFY(clickButtonScrolled(QStringLiteral("vegaParams_row_SYS_CLK_HZ"),
                                        QStringLiteral("vegaParams_listView")));
            QVERIFY(verifyText(QStringLiteral("vegaParams_detailName"), QStringLiteral("SYS_CLK_HZ"),
                               QStringLiteral("Detail pane after selecting SYS_CLK_HZ")));
            QVERIFY(verifyEnabled(QStringLiteral("vegaParams_draftInput"), false, QStringLiteral("SYS_CLK_HZ input")));
            QVERIFY(verifyEnabled(QStringLiteral("vegaParams_applyButton"), false, QStringLiteral("SYS_CLK_HZ apply")));

            // Writable parameter selection -> local invalid input rejected before Apply
            QVERIFY(clickButtonScrolled(QStringLiteral("vegaParams_row_IMU_WARMUP"),
                                        QStringLiteral("vegaParams_listView")));
            QVERIFY(verifyText(QStringLiteral("vegaParams_detailName"), QStringLiteral("IMU_WARMUP"),
                               QStringLiteral("Detail pane after selecting IMU_WARMUP")));
            QVERIFY(clickButtonScrolled(QStringLiteral("vegaParams_draftInput"),
                                        QStringLiteral("vegaParams_detailFlickable")));
            QTest::keyClick(_window, Qt::Key_A, Qt::ControlModifier);
            typeTextIntoWindow(_window, QStringLiteral("abc"));
            QVERIFY(
                verifyEnabled(QStringLiteral("vegaParams_applyButton"), false, QStringLiteral("Invalid text input")));

            // Valid value -> Apply to RAM -> confirmed banner and confirmedDisplayValue update
            QVERIFY(clickButtonScrolled(QStringLiteral("vegaParams_draftInput"),
                                        QStringLiteral("vegaParams_detailFlickable")));
            QTest::keyClick(_window, Qt::Key_A, Qt::ControlModifier);
            typeTextIntoWindow(_window, QStringLiteral("12"));
            QVERIFY(verifyEnabled(QStringLiteral("vegaParams_applyButton"), true,
                                  QStringLiteral("Valid IMU_WARMUP draft")));
            QVERIFY(clickButtonScrolled(QStringLiteral("vegaParams_applyButton"),
                                        QStringLiteral("vegaParams_detailFlickable")));
            QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("IMU_WARMUP"))->confirmedValue(), 12,
                                      TestTimeout::mediumMs());
            QVERIFY(
                verifyText(QStringLiteral("vegaParams_statusBannerText"),
                           QStringLiteral("Parameter updated in firmware RAM. Save to Flash to persist across reboot."),
                           QStringLiteral("Post-write RAM notice")));
            QTRY_VERIFY_WITH_TIMEOUT(!ctrl->writeInProgress(), TestTimeout::mediumMs());

            // Simulated timeout followed by Retry button click
            mockLink->setParamSetFailureMode(MockLink::FailParamSetNoAck);
            ignoreLogMessage(
                "Utilities.StateMachine.QGCStateMachine", QtWarningMsg,
                QRegularExpression(QStringLiteral("Timeout \"ParameterManager PARAM_SET:WaitForParamResponseState\"")));
            expectAppMessage(QRegularExpression(QStringLiteral("Parameter write failed")));
            QVERIFY(clickButtonScrolled(QStringLiteral("vegaParams_draftInput"),
                                        QStringLiteral("vegaParams_detailFlickable")));
            QTest::keyClick(_window, Qt::Key_A, Qt::ControlModifier);
            typeTextIntoWindow(_window, QStringLiteral("16"));
            QVERIFY(clickButtonScrolled(QStringLiteral("vegaParams_applyButton"),
                                        QStringLiteral("vegaParams_detailFlickable")));
            QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("IMU_WARMUP"))->writeState(),
                                      static_cast<int>(VEGAParameterController::WriteState::WriteTimedOut),
                                      TestTimeout::mediumMs());
            QCOMPARE(ctrl->entryForName(QStringLiteral("IMU_WARMUP"))->confirmedValue(), 12);
            QVERIFY2(acceptDialog(TestTimeout::shortMs()), "Failed to accept Parameter write failed dialog");
            QTRY_VERIFY_WITH_TIMEOUT(!findVisibleItem(_rootItem, QStringLiteral("popupDialog_acceptButton"), 0),
                                     TestTimeout::shortMs());
            verifyExpectedLogMessage();
            QTRY_VERIFY_WITH_TIMEOUT(!ctrl->writeInProgress(), TestTimeout::mediumMs());
            QVERIFY(findVisibleItemScrolled(QStringLiteral("vegaParams_retryButton"),
                                            QStringLiteral("vegaParams_detailFlickable")));

            mockLink->setParamSetFailureMode(MockLink::FailParamSetNone);
            QVERIFY(clickButtonScrolled(QStringLiteral("vegaParams_retryButton"),
                                        QStringLiteral("vegaParams_detailFlickable")));
            QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("IMU_WARMUP"))->confirmedValue(), 16,
                                      TestTimeout::mediumMs());
            QTRY_VERIFY_WITH_TIMEOUT(!ctrl->writeInProgress(), TestTimeout::mediumMs());

            // Enum parameter selection exercises vegaParams_enumCombo visibility, model, and draft/apply flow
            QVERIFY(clickButtonScrolled(QStringLiteral("vegaParams_row_FRAME_TYPE"),
                                        QStringLiteral("vegaParams_listView")));
            QVERIFY(verifyText(QStringLiteral("vegaParams_detailName"), QStringLiteral("FRAME_TYPE"),
                               QStringLiteral("Detail pane after selecting FRAME_TYPE")));
            QQuickItem* const enumCombo = findVisibleItemScrolled(QStringLiteral("vegaParams_enumCombo"),
                                                                  QStringLiteral("vegaParams_detailFlickable"));
            QVERIFY2(enumCombo, "vegaParams_enumCombo must be visible for FRAME_TYPE");
            QVERIFY(
                verifyEnabled(QStringLiteral("vegaParams_enumCombo"), true, QStringLiteral("FRAME_TYPE enum combo")));
            QCOMPARE(enumCombo->property("currentIndex").toInt(), 1);
            QVERIFY(QMetaObject::invokeMethod(enumCombo, "activated", Q_ARG(int, 0)));
            QCOMPARE(ctrl->entryForName(QStringLiteral("FRAME_TYPE"))->draftText(), QStringLiteral("0"));
            QVERIFY(
                verifyEnabled(QStringLiteral("vegaParams_applyButton"), true, QStringLiteral("FRAME_TYPE enum draft")));
            expectAppMessage(QRegularExpression(QStringLiteral("Vehicle reboot required")));
            QVERIFY(clickButtonScrolled(QStringLiteral("vegaParams_applyButton"),
                                        QStringLiteral("vegaParams_detailFlickable")));
            QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("FRAME_TYPE"))->confirmedDisplayValue(),
                                      QStringLiteral("Plus (0)"), TestTimeout::mediumMs());
            QTRY_VERIFY_WITH_TIMEOUT(!ctrl->writeInProgress(), TestTimeout::mediumMs());
            QVERIFY2(acceptDialog(TestTimeout::shortMs()), "Failed to accept Vehicle reboot required dialog");
            QTRY_VERIFY_WITH_TIMEOUT(!findVisibleItem(_rootItem, QStringLiteral("popupDialog_acceptButton"), 0),
                                     TestTimeout::shortMs());
            verifyExpectedLogMessage();

            QVERIFY(QMetaObject::invokeMethod(enumCombo, "activated", Q_ARG(int, 1)));
            QCOMPARE(ctrl->entryForName(QStringLiteral("FRAME_TYPE"))->draftText(), QStringLiteral("1"));
            QVERIFY(
                verifyEnabled(QStringLiteral("vegaParams_applyButton"), true, QStringLiteral("FRAME_TYPE X draft")));
            QVERIFY(clickButtonScrolled(QStringLiteral("vegaParams_applyButton"),
                                        QStringLiteral("vegaParams_detailFlickable")));
            QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("FRAME_TYPE"))->confirmedDisplayValue(),
                                      QStringLiteral("X (1)"), TestTimeout::mediumMs());
            QTRY_VERIFY_WITH_TIMEOUT(!ctrl->writeInProgress(), TestTimeout::mediumMs());
        });
}

void VEGAVehicleConfigUITest::_testVegaFrameConfigurationUI()
{
    runWithMockLink(
        [] { return MockLink::startVegaAriesMockLink(); },
        [&](QPointer<MockLink> mockLink, Vehicle* vehicle) {
            QVERIFY(vehicle);
            auto* const autoPilot = qobject_cast<VEGAAutoPilotPlugin*>(vehicle->autopilotPlugin());
            QVERIFY(autoPilot);
            VEGAParameterController* const ctrl = autoPilot->parameterController();
            QVERIFY(ctrl);

            QTRY_COMPARE_WITH_TIMEOUT(ctrl->readState(), VEGAParameterController::ReadState::Loaded,
                                      TestTimeout::mediumMs());

            navigateToConfigureView();
            if (QTest::currentTestFailed()) {
                return;
            }

            QQuickItem* const frameNavBtn = findVisibleItem(_rootItem, QStringLiteral("vegaConfig_nav_frame"), 3000);
            QVERIFY(frameNavBtn);
            QVERIFY(scrollIntoView(frameNavBtn, QStringLiteral("vegaConfig_navFlickable")));
            QVERIFY(clickButton(QStringLiteral("vegaConfig_nav_frame")));
            QVERIFY(findVisibleItem(_rootItem, QStringLiteral("vegaFrame_root"), 3000));
            QVERIFY(findVisibleItem(_rootItem, QStringLiteral("vegaFrame_ramBanner"), 3000));
            QVERIFY(
                findVisibleItemScrolled(QStringLiteral("vegaFrame_classFixedBadge"), QStringLiteral("vegaFrame_root")));
            QVERIFY(findVisibleItemScrolled(QStringLiteral("vegaFrame_servoOutputsValue"),
                                            QStringLiteral("vegaFrame_root")));
            QVERIFY(verifyEnabled(QStringLiteral("vegaFrame_disabledMotorTestBtn"), false,
                                  QStringLiteral("VEGA motor test button")));
            QVERIFY(
                findVisibleItemScrolled(QStringLiteral("vegaFrame_flashSaveBtn"), QStringLiteral("vegaFrame_root")));
            QVERIFY(findVisibleItemScrolled(QStringLiteral("vegaFrame_brdRotCombo"), QStringLiteral("vegaFrame_root")));

            QQuickItem* const frameSvg = findVisibleItem(_rootItem, QStringLiteral("vegaFrame_airframeSvg"), 3000);
            QVERIFY(frameSvg);
            QCOMPARE(frameSvg->property("source").toString(), QStringLiteral("/qmlimages/Airframe/QuadRotorX.svg"));

            // Selecting Quad Plus updates only local draft; confirmed value & icon must stay X until ACK
            QVERIFY(clickButtonScrolled(QStringLiteral("vegaFrame_selectPlus"), QStringLiteral("vegaFrame_root")));
            QCOMPARE(ctrl->entryForName(QStringLiteral("FRAME_TYPE"))->confirmedValue(), 1);
            QCOMPARE(frameSvg->property("source").toString(), QStringLiteral("/qmlimages/Airframe/QuadRotorX.svg"));

            // Apply -> wait for confirmed firmware RAM ACK -> icon & confirmed label update to Plus
            expectAppMessage(QRegularExpression(QStringLiteral("Vehicle reboot required")));
            QVERIFY(clickButtonScrolled(QStringLiteral("vegaFrame_applyButton"), QStringLiteral("vegaFrame_root")));
            QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("FRAME_TYPE"))->confirmedValue(), 0,
                                      TestTimeout::mediumMs());
            QTRY_COMPARE_WITH_TIMEOUT(frameSvg->property("source").toString(),
                                      QStringLiteral("/qmlimages/Airframe/QuadRotorPlus.svg"), 3000);
            QTRY_VERIFY_WITH_TIMEOUT(!ctrl->writeInProgress(), TestTimeout::mediumMs());
            verifyExpectedLogMessage();

            // Simulate reboot + refresh restores X (1) in UI
            mockLink->simulateVegaReboot();
            ctrl->refreshParameters();
            QTRY_COMPARE_WITH_TIMEOUT(frameSvg->property("source").toString(),
                                      QStringLiteral("/qmlimages/Airframe/QuadRotorX.svg"), TestTimeout::mediumMs());
        });
}

void VEGAVehicleConfigUITest::_testVegaPhase3PagesAndControls()
{
    runWithMockLink(
        [] { return MockLink::startVegaAriesMockLink(); },
        [&](QPointer<MockLink> mockLink, Vehicle* vehicle) {
            QVERIFY(vehicle);
            auto* const autoPilot = qobject_cast<VEGAAutoPilotPlugin*>(vehicle->autopilotPlugin());
            QVERIFY(autoPilot);
            VEGAParameterController* const ctrl = autoPilot->parameterController();
            VEGATelemetryModel* const telemetry = autoPilot->telemetry();
            QVERIFY(ctrl && telemetry);

            QTRY_COMPARE_WITH_TIMEOUT(ctrl->readState(), VEGAParameterController::ReadState::Loaded,
                                      TestTimeout::mediumMs());

            mockLink->setVegaPrearmFailMask(0x0600U);
            mockLink->setVegaSysErrorCounters(1, 0, 2, 0);
            mockLink->setVegaBatteryVoltageMv(11850);
            mockLink->setVegaPowerRippleMv(85.0f);
            mockLink->setVegaAttitudeDeg(5.0f, -2.5f, 90.0f);
            mockLink->setVegaBaroReadings(1010.0f, 25.0f, 2.5f);
            mockLink->setVegaSensorHealth(true, true, true, true);
            mockLink->setVegaSystemHealth(MAV_STATE_ACTIVE, 0, 22.5f, 45.0f, 200.0f);
            mockLink->emitVegaStatusText(MAV_SEVERITY_INFO, QStringLiteral("Phase3 diag check"));
            mockLink->emitVegaTelemetryBurst();

            QTRY_VERIFY_WITH_TIMEOUT(telemetry->batteryVoltageValid() && telemetry->powerRippleValid() &&
                                         telemetry->sysHealthValid() && telemetry->prearmMaskValid() &&
                                         (telemetry->healthLogCount() >= 1),
                                     TestTimeout::mediumMs());

            navigateToConfigureView();
            if (QTest::currentTestFailed()) {
                return;
            }

            // 1. Summary page live telemetry, Pre-Arm Blockers drawer, and dynamic update
            QVERIFY(clickButtonScrolled(QStringLiteral("vegaConfig_nav_summary"),
                                        QStringLiteral("vegaConfig_navFlickable")));
            QVERIFY(findVisibleItem(_rootItem, QStringLiteral("vegaSummary_root"), 3000));
            QQuickItem* const summaryBatt =
                findVisibleItemScrolled(QStringLiteral("vegaSummary_batteryValue"), QStringLiteral("vegaSummary_root"));
            QVERIFY(summaryBatt);
            QTRY_VERIFY_WITH_TIMEOUT(summaryBatt->property("text").toString().contains(QStringLiteral("11.85 V")),
                                     TestTimeout::mediumMs());
            QQuickItem* const summaryHealth = findVisibleItemScrolled(QStringLiteral("vegaSummary_systemHealthValue"),
                                                                      QStringLiteral("vegaSummary_root"));
            QVERIFY(summaryHealth);
            QVERIFY(summaryHealth->property("text").toString().contains(QStringLiteral("Pre-Arm Blocked")));
            QVERIFY(
                clickButtonScrolled(QStringLiteral("vegaSummary_prearmToggle"), QStringLiteral("vegaSummary_root")));
            QVERIFY(findVisibleItemScrolled(QStringLiteral("vegaSummary_prearmDrawer"),
                                            QStringLiteral("vegaSummary_root")));

            // 2. Sensors page: disabled runtime calibration, live readings, and RAM param edit + rejection
            QVERIFY(clickButtonScrolled(QStringLiteral("vegaConfig_nav_sensors"),
                                        QStringLiteral("vegaConfig_navFlickable")));
            QVERIFY(findVisibleItem(_rootItem, QStringLiteral("vegaSensors_root"), 3000));
            QVERIFY(findVisibleItem(_rootItem, QStringLiteral("vegaSensors_calibrationAvailabilityBanner"), 3000));
            QQuickItem* const magBadge =
                findVisibleItemScrolled(QStringLiteral("vegaSensors_magBadge"), QStringLiteral("vegaSensors_root"));
            QVERIFY(magBadge);
            QCOMPARE(magBadge->property("capabilityState").toInt(),
                     static_cast<int>(VEGACapabilityModel::CapabilityState::Unsupported));

            QVERIFY(
                findVisibleItemScrolled(QStringLiteral("vegaSensors_btnGyroCal"), QStringLiteral("vegaSensors_root")));
            QVERIFY(verifyEnabled(QStringLiteral("vegaSensors_btnGyroCal"), true, QStringLiteral("Gyro Cal button")));
            QVERIFY(verifyEnabled(QStringLiteral("vegaSensors_btnAccelCal"), true, QStringLiteral("Accel Cal button")));
            QVERIFY(verifyEnabled(QStringLiteral("vegaSensors_btnCompassCal"), false,
                                  QStringLiteral("Compass Cal button")));

            QQuickItem* const gyroBiasInput = findVisibleItemScrolled(
                QStringLiteral("vegaSensors_param_GYRO_BIAS_X_MDPS_input"), QStringLiteral("vegaSensors_root"));
            QVERIFY(gyroBiasInput);
            QVERIFY(clickButtonScrolled(QStringLiteral("vegaSensors_param_GYRO_BIAS_X_MDPS_input"),
                                        QStringLiteral("vegaSensors_root")));
            QMetaObject::invokeMethod(gyroBiasInput, "selectAll");
            typeTextIntoWindow(_window, QStringLiteral("420"));
            QVERIFY(clickButtonScrolled(QStringLiteral("vegaSensors_param_GYRO_BIAS_X_MDPS_applyButton"),
                                        QStringLiteral("vegaSensors_root")));
            QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("GYRO_BIAS_X_MDPS"))->confirmedValue(), 420,
                                      TestTimeout::mediumMs());
            QTRY_VERIFY_WITH_TIMEOUT(!ctrl->writeInProgress(), TestTimeout::mediumMs());

            // 3. Power page: live SYS_STATUS voltage + PWR_RIP + explicit unsupported current/SoC
            QVERIFY(
                clickButtonScrolled(QStringLiteral("vegaConfig_nav_power"), QStringLiteral("vegaConfig_navFlickable")));
            QVERIFY(findVisibleItem(_rootItem, QStringLiteral("vegaPower_root"), 3000));
            QQuickItem* const powerVolt =
                findVisibleItemScrolled(QStringLiteral("vegaPower_voltageValue"), QStringLiteral("vegaPower_root"));
            QVERIFY(powerVolt);
            QVERIFY(powerVolt->property("text").toString().contains(QStringLiteral("11.85 V")));
            QQuickItem* const powerRip =
                findVisibleItemScrolled(QStringLiteral("vegaPower_rippleValue"), QStringLiteral("vegaPower_root"));
            QVERIFY(powerRip);
            QVERIFY(powerRip->property("text").toString().contains(QStringLiteral("85.0 mV")));
            QQuickItem* const currentBadge =
                findVisibleItemScrolled(QStringLiteral("vegaPower_currentBadge"), QStringLiteral("vegaPower_root"));
            QQuickItem* const percentBadge =
                findVisibleItemScrolled(QStringLiteral("vegaPower_percentBadge"), QStringLiteral("vegaPower_root"));
            QVERIFY(currentBadge && percentBadge);
            QCOMPARE(currentBadge->property("capabilityState").toInt(),
                     static_cast<int>(VEGACapabilityModel::CapabilityState::Unsupported));
            QCOMPARE(percentBadge->property("capabilityState").toInt(),
                     static_cast<int>(VEGACapabilityModel::CapabilityState::Unsupported));
            QVERIFY(
                findVisibleItemScrolled(QStringLiteral("vegaPower_BATT_WARN_LO_MV"), QStringLiteral("vegaPower_root")));

            // 4. Radio page: 0 channels, unavailable RSSI, UART2 clarity, disabled RC cal
            QVERIFY(
                clickButtonScrolled(QStringLiteral("vegaConfig_nav_radio"), QStringLiteral("vegaConfig_navFlickable")));
            QVERIFY(findVisibleItem(_rootItem, QStringLiteral("vegaRadio_root"), 3000));
            QQuickItem* const chanCount = findVisibleItemScrolled(QStringLiteral("vegaRadio_channelCountValue"),
                                                                  QStringLiteral("vegaRadio_root"));
            QQuickItem* const rssiVal =
                findVisibleItemScrolled(QStringLiteral("vegaRadio_rssiValue"), QStringLiteral("vegaRadio_root"));
            QVERIFY(chanCount && rssiVal);
            QCOMPARE(chanCount->property("text").toString(), QStringLiteral("0"));
            QVERIFY(rssiVal->property("text").toString().contains(QStringLiteral("Unavailable")));
            QVERIFY(
                findVisibleItemScrolled(QStringLiteral("vegaRadio_btnCalibrate"), QStringLiteral("vegaRadio_root")));
            QVERIFY(
                verifyEnabled(QStringLiteral("vegaRadio_btnCalibrate"), false, QStringLiteral("RC calibrate button")));

            // 5. Safety page: sys_health metrics, STATUSTEXT log + Clear, disabled arming/failsafe/RTL
            QVERIFY(clickButtonScrolled(QStringLiteral("vegaConfig_nav_safety"),
                                        QStringLiteral("vegaConfig_navFlickable")));
            QVERIFY(findVisibleItem(_rootItem, QStringLiteral("vegaSafety_root"), 3000));
            QQuickItem* const cpuVal =
                findVisibleItemScrolled(QStringLiteral("vegaSafety_cpuPctValue"), QStringLiteral("vegaSafety_root"));
            QQuickItem* const loopVal =
                findVisibleItemScrolled(QStringLiteral("vegaSafety_loopHzValue"), QStringLiteral("vegaSafety_root"));
            QVERIFY(cpuVal && loopVal);
            QVERIFY(cpuVal->property("text").toString().contains(QStringLiteral("22.5%")));
            QVERIFY(loopVal->property("text").toString().contains(QStringLiteral("200")));
            QVERIFY(clickButtonScrolled(QStringLiteral("vegaSafety_clearLogBtn"), QStringLiteral("vegaSafety_root")));
            QCOMPARE(telemetry->healthLogCount(), 0);
            QVERIFY(
                findVisibleItemScrolled(QStringLiteral("vegaSafety_btnTestArm"), QStringLiteral("vegaSafety_root")));
            QVERIFY(
                verifyEnabled(QStringLiteral("vegaSafety_btnTestArm"), false, QStringLiteral("VEGA Arm test button")));
        });
}

void VEGAVehicleConfigUITest::_testVegaPhase4FlightOpsAndPlanViewUI()
{
    runWithMockLink(
        [] { return MockLink::startVegaAriesMockLink(); },
        [&](QPointer<MockLink> mockLink, Vehicle* vehicle) {
            QVERIFY(vehicle);
            auto* const autoPilot = qobject_cast<VEGAAutoPilotPlugin*>(vehicle->autopilotPlugin());
            QVERIFY(autoPilot);
            VEGATelemetryModel* const telemetry = autoPilot->telemetry();
            QVERIFY(telemetry);

            mockLink->setVegaBatteryVoltageMv(11850);
            mockLink->setVegaGnssFix(GPS_FIX_TYPE_3D_FIX, 10, 37.4220, -122.0841, 42.0, 3.6);
            mockLink->setVegaAttitudeDeg(6.0f, -3.0f, 135.0f);
            mockLink->setVegaBaroReadings(1011.0f, 20.0f, 4.2f);
            mockLink->emitVegaTelemetryBurst();

            QTRY_VERIFY_WITH_TIMEOUT(telemetry->gnssFixValid() && telemetry->batteryVoltageValid(),
                                     TestTimeout::mediumMs());

            navigateToConfigureView();
            if (QTest::currentTestFailed()) {
                return;
            }

            // 1. VEGA Flight Operations & Live Telemetry Dashboard
            QVERIFY(clickButtonScrolled(QStringLiteral("vegaConfig_nav_flightOps"),
                                        QStringLiteral("vegaConfig_navFlickable")));
            QVERIFY(findVisibleItem(_rootItem, QStringLiteral("vegaFlightOps_root"), 3000));
            QVERIFY(findVisibleItemScrolled(QStringLiteral("vegaFlightOps_modeArmedRow"),
                                            QStringLiteral("vegaFlightOps_root")));
            QVERIFY(
                findVisibleItemScrolled(QStringLiteral("vegaFlightOps_btnArm"), QStringLiteral("vegaFlightOps_root")));
            QVERIFY(verifyEnabled(QStringLiteral("vegaFlightOps_btnArm"), false, QStringLiteral("VEGA Arm button")));
            QVERIFY(verifyEnabled(QStringLiteral("vegaFlightOps_btnTakeoff"), false,
                                  QStringLiteral("VEGA Takeoff button")));
            QVERIFY(verifyEnabled(QStringLiteral("vegaFlightOps_btnRtl"), false, QStringLiteral("VEGA RTL button")));

            // Trigger safe MAVLink query and mission sync probes
            QVERIFY(clickButtonScrolled(QStringLiteral("vegaFlightOps_btnQueryVersion"),
                                        QStringLiteral("vegaFlightOps_root")));
            QTRY_VERIFY_WITH_TIMEOUT(telemetry->commandHistoryCount() >= 1, TestTimeout::mediumMs());
            QVERIFY(clickButtonScrolled(QStringLiteral("vegaFlightOps_btnDownloadMission"),
                                        QStringLiteral("vegaFlightOps_root")));
            QTRY_VERIFY_WITH_TIMEOUT(telemetry->missionSyncStatus().contains(QStringLiteral("Synced")),
                                     TestTimeout::mediumMs());
            QVERIFY(clickButtonScrolled(QStringLiteral("vegaFlightOps_clearHistoryBtn"),
                                        QStringLiteral("vegaFlightOps_root")));
            QTRY_COMPARE_WITH_TIMEOUT(telemetry->commandHistoryCount(), 0, TestTimeout::mediumMs());

            // 2. Manual flight mode switching enabled when telemetry link active
            QVERIFY(clickButtonScrolled(QStringLiteral("vegaConfig_nav_flightModes"),
                                        QStringLiteral("vegaConfig_navFlickable")));
            QVERIFY(findVisibleItem(_rootItem, QStringLiteral("vegaFlightModes_root"), 3000));
            QVERIFY(verifyEnabled(QStringLiteral("vegaFlightModes_modeSelect"), true,
                                  QStringLiteral("VEGA flight mode selector")));

            // 3. Mission upload is supported; the toolbar also requires a non-empty plan.
            QVERIFY(telemetry->missionUploadSupported());
            QVERIFY(clickToolSelectDropdownButton(QStringLiteral("toolbar_viewPlan")));
            QQuickItem* const uploadBtn = findVisibleItem(_rootItem, QStringLiteral("planToolbar_uploadButton"), 3000);
            QVERIFY(uploadBtn);
            QQuickItem* const statusHint = findVisibleItem(_rootItem, QStringLiteral("planToolbar_statusHint"), 3000);
            QVERIFY(statusHint);
            QVERIFY(
                !statusHint->property("text").toString().contains(QStringLiteral("unsupported"), Qt::CaseInsensitive));
        });
}

void VEGAVehicleConfigUITest::_testVegaFlightOpsCommandGatesUI()
{
    runWithMockLink(
        [] { return MockLink::startVegaAriesMockLink(); },
        [&](QPointer<MockLink> mockLink, Vehicle* vehicle) {
            QVERIFY(vehicle);
            auto* const autoPilot = qobject_cast<VEGAAutoPilotPlugin*>(vehicle->autopilotPlugin());
            QVERIFY(autoPilot);
            VEGATelemetryModel* const telemetry = autoPilot->telemetry();
            VEGACapabilityModel* const capabilities = autoPilot->capabilities();
            QVERIFY(telemetry && capabilities);

            const auto rowValue = [&](const QString& objName) {
                QQuickItem* const row = findVisibleItemScrolled(objName, QStringLiteral("vegaFlightOps_root"));
                return row ? row->property("value").toString() : QString();
            };

            navigateToConfigureView();
            if (QTest::currentTestFailed()) {
                return;
            }
            QVERIFY(clickButtonScrolled(QStringLiteral("vegaConfig_nav_flightOps"),
                                        QStringLiteral("vegaConfig_navFlickable")));
            QVERIFY(findVisibleItem(_rootItem, QStringLiteral("vegaFlightOps_root"), 3000));

            // Suspend MockLink periodic telemetry only after navigating to Flight Ops so
            // slow offscreen page load cannot trip VehicleLinkManager::communicationLost().
            mockLink->setVegaTelemetrySuspended(true);

            const uint8_t sysId = static_cast<uint8_t>(vehicle->id());
            const uint8_t compId = static_cast<uint8_t>(vehicle->defaultComponentId());
            const auto sendMsg = [&](const mavlink_message_t& m) { emit vehicle->mavlinkMessageReceived(m); };

            const auto sendHeartbeatArmed = [&]() {
                mavlink_message_t msg{};
                mavlink_heartbeat_t hb{};
                hb.type = MAV_TYPE_QUADROTOR;
                hb.autopilot = MAV_AUTOPILOT_GENERIC;
                hb.base_mode = MAV_MODE_FLAG_CUSTOM_MODE_ENABLED | MAV_MODE_FLAG_SAFETY_ARMED;
                hb.system_status = MAV_STATE_ACTIVE;
                mavlink_msg_heartbeat_encode(sysId, compId, &msg, &hb);
                sendMsg(msg);
            };
            const auto sendSysStatusBaro = [&](bool baroOk) {
                mavlink_message_t msg{};
                mavlink_sys_status_t sys{};
                sys.onboard_control_sensors_present = MAV_SYS_STATUS_SENSOR_ABSOLUTE_PRESSURE;
                sys.onboard_control_sensors_enabled = MAV_SYS_STATUS_SENSOR_ABSOLUTE_PRESSURE;
                sys.onboard_control_sensors_health = baroOk ? MAV_SYS_STATUS_SENSOR_ABSOLUTE_PRESSURE : 0U;
                sys.voltage_battery = 11850;
                sys.current_battery = -1;
                sys.battery_remaining = -1;
                mavlink_msg_sys_status_encode(sysId, compId, &msg, &sys);
                sendMsg(msg);
            };
            const auto sendAttitude = [&](float rollRad) {
                mavlink_message_t msg{};
                mavlink_attitude_t att{};
                att.roll = rollRad;
                att.pitch = 0.0f;
                att.yaw = 0.1f;
                mavlink_msg_attitude_encode(sysId, compId, &msg, &att);
                sendMsg(msg);
            };
            const auto sendHighresBaro = [&]() {
                mavlink_message_t msg{};
                mavlink_highres_imu_t imu{};
                imu.abs_pressure = 1011.2f;
                imu.pressure_alt = 4.2f;
                imu.fields_updated = 0x0A00U;
                mavlink_msg_highres_imu_encode(sysId, compId, &msg, &imu);
                sendMsg(msg);
            };
            const auto sendRelAlt = [&](int32_t relAltMm) {
                mavlink_message_t msg{};
                mavlink_global_position_int_t pos{};
                pos.lat = 374220000;
                pos.lon = -1220841000;
                pos.alt = 42000;
                pos.relative_alt = relAltMm;
                mavlink_msg_global_position_int_encode(sysId, compId, &msg, &pos);
                sendMsg(msg);
            };
            const auto sendGps = [&](uint8_t fixType) {
                mavlink_message_t msg{};
                mavlink_gps_raw_int_t gps{};
                gps.fix_type = fixType;
                gps.lat = 374220000;
                gps.lon = -1220841000;
                gps.alt = 42000;
                gps.eph = 100;
                gps.vel = 200;
                gps.cog = 9000;
                gps.satellites_visible = 10;
                mavlink_msg_gps_raw_int_encode(sysId, compId, &msg, &gps);
                sendMsg(msg);
            };
            const auto sendHome = [&]() {
                mavlink_message_t msg{};
                mavlink_home_position_t home{};
                home.latitude = 374220000;
                home.longitude = -1220841000;
                home.altitude = 42000;
                mavlink_msg_home_position_encode(sysId, compId, &msg, &home);
                mockLink->respondWithMavlinkMessage(msg);
            };

            // 1. Force Arm and Loiter are permanently disabled and send no commands
            QQuickItem* const btnForceArm =
                findVisibleItemScrolled(QStringLiteral("vegaFlightOps_btnForceArm"),
                                        QStringLiteral("vegaFlightOps_root"));
            QQuickItem* const btnHold =
                findVisibleItemScrolled(QStringLiteral("vegaFlightOps_btnHold"), QStringLiteral("vegaFlightOps_root"));
            QVERIFY(btnForceArm && btnHold);
            QCOMPARE(btnForceArm->isEnabled(), false);
            QCOMPARE(btnHold->isEnabled(), false);
            QCOMPARE(btnForceArm->property("text").toString(), QStringLiteral("Force Arm Disabled"));
            QCOMPARE(btnHold->property("text").toString(), QStringLiteral("Position Hold Not Implemented"));
            QVERIFY(rowValue(QStringLiteral("vegaFlightOps_forceArmReasonRow"))
                        .contains(QStringLiteral("FLIGHT_UNLOCK")));
            QVERIFY(rowValue(QStringLiteral("vegaFlightOps_loiterReasonRow"))
                        .contains(QStringLiteral("Position Hold Not Implemented")));
            QMetaObject::invokeMethod(btnForceArm, "clicked");
            QMetaObject::invokeMethod(btnHold, "clicked");
            QCOMPARE(telemetry->commandHistoryCount(), 0);

            // 2. Armed with valid att/baro/alt/3D GNSS but NO home -> Takeoff & Land enabled, RTL blocked
            QVERIFY(!vehicle->homePosition().isValid());
            sendHeartbeatArmed();
            sendSysStatusBaro(true);
            sendAttitude(0.05f);
            sendHighresBaro();
            sendRelAlt(4200);
            sendGps(GPS_FIX_TYPE_3D_FIX);
            QTRY_VERIFY_WITH_TIMEOUT(telemetry->heartbeatFresh() && telemetry->armed() && telemetry->attitudeValid() &&
                                         telemetry->baroHealthy() && telemetry->relativeAltValid() &&
                                         telemetry->gnssFixValid(),
                                     TestTimeout::mediumMs());
            QVERIFY(verifyEnabled(QStringLiteral("vegaFlightOps_btnTakeoff"), true, QStringLiteral("Takeoff")));
            QVERIFY(verifyEnabled(QStringLiteral("vegaFlightOps_btnLand"), true, QStringLiteral("Land")));
            QVERIFY(verifyEnabled(QStringLiteral("vegaFlightOps_btnRtl"), false, QStringLiteral("RTL without home")));
            QVERIFY(rowValue(QStringLiteral("vegaFlightOps_rtlReasonRow"))
                        .contains(QStringLiteral("home position invalid")));

            // 3. Valid home enables RTL
            sendHome();
            sendHeartbeatArmed();
            QTRY_VERIFY_WITH_TIMEOUT(vehicle->homePosition().isValid(), TestTimeout::mediumMs());
            QVERIFY(verifyEnabled(QStringLiteral("vegaFlightOps_btnRtl"), true, QStringLiteral("RTL with home")));

            // 4. 2D GNSS blocks RTL only
            sendHeartbeatArmed();
            sendGps(GPS_FIX_TYPE_2D_FIX);
            QTRY_VERIFY_WITH_TIMEOUT(telemetry->gnssFixType() == 2, TestTimeout::mediumMs());
            QVERIFY(verifyEnabled(QStringLiteral("vegaFlightOps_btnRtl"), false, QStringLiteral("RTL on 2D fix")));
            QVERIFY(rowValue(QStringLiteral("vegaFlightOps_rtlReasonRow"))
                        .contains(QStringLiteral("GNSS 3D fix unavailable")));
            QVERIFY(verifyEnabled(QStringLiteral("vegaFlightOps_btnLand"), true, QStringLiteral("Land on 2D fix")));
            sendGps(GPS_FIX_TYPE_3D_FIX);

            // 5. Invalid attitude (NaN) blocks Takeoff, Land, RTL
            sendHeartbeatArmed();
            sendAttitude(std::numeric_limits<float>::quiet_NaN());
            QTRY_VERIFY_WITH_TIMEOUT(!telemetry->attitudeValid(), TestTimeout::mediumMs());
            QVERIFY(verifyEnabled(QStringLiteral("vegaFlightOps_btnTakeoff"), false, QStringLiteral("Takeoff no att")));
            QVERIFY(verifyEnabled(QStringLiteral("vegaFlightOps_btnLand"), false, QStringLiteral("Land no att")));
            QVERIFY(verifyEnabled(QStringLiteral("vegaFlightOps_btnRtl"), false, QStringLiteral("RTL no att")));
            QVERIFY(rowValue(QStringLiteral("vegaFlightOps_landReasonRow"))
                        .contains(QStringLiteral("attitude invalid")));
            sendAttitude(0.05f);

            // 6. Unhealthy barometer blocks Takeoff, Land, RTL
            sendHeartbeatArmed();
            sendSysStatusBaro(false);
            QTRY_VERIFY_WITH_TIMEOUT(!telemetry->baroHealthy() && !telemetry->relativeAltValid(),
                                     TestTimeout::mediumMs());
            QVERIFY(verifyEnabled(QStringLiteral("vegaFlightOps_btnTakeoff"), false, QStringLiteral("Takeoff no baro")));
            QVERIFY(verifyEnabled(QStringLiteral("vegaFlightOps_btnLand"), false, QStringLiteral("Land no baro")));
            QVERIFY(verifyEnabled(QStringLiteral("vegaFlightOps_btnRtl"), false, QStringLiteral("RTL no baro")));
            QVERIFY(rowValue(QStringLiteral("vegaFlightOps_landReasonRow"))
                        .contains(QStringLiteral("barometer unhealthy")));
            sendHeartbeatArmed();
            sendSysStatusBaro(true);
            sendHighresBaro();
            sendRelAlt(4200);
            QTRY_VERIFY_WITH_TIMEOUT(telemetry->baroHealthy() && telemetry->relativeAltValid(),
                                     TestTimeout::mediumMs());

            // 7. Invalid relative altitude (INT32_MAX) blocks Takeoff, Land, RTL
            sendRelAlt(std::numeric_limits<int32_t>::max());
            QTRY_VERIFY_WITH_TIMEOUT(!telemetry->relativeAltValid(), TestTimeout::mediumMs());
            QVERIFY(verifyEnabled(QStringLiteral("vegaFlightOps_btnTakeoff"), false, QStringLiteral("Takeoff bad alt")));
            QVERIFY(verifyEnabled(QStringLiteral("vegaFlightOps_btnLand"), false, QStringLiteral("Land bad alt")));
            QVERIFY(verifyEnabled(QStringLiteral("vegaFlightOps_btnRtl"), false, QStringLiteral("RTL bad alt")));
            QVERIFY(rowValue(QStringLiteral("vegaFlightOps_takeoffReasonRow"))
                        .contains(QStringLiteral("relative altitude invalid")));
            sendRelAlt(4200);
            sendHeartbeatArmed();

            // 8. Stale HEARTBEAT blocks Takeoff/Land/RTL while keeping Abort (185) available if supported
            telemetry->setStaleTimeoutMs(180);
            QTRY_VERIFY_WITH_TIMEOUT(([&]() {
                                         sendSysStatusBaro(true);
                                         telemetry->evaluateStaleness();
                                         return !telemetry->heartbeatFresh();
                                     })(),
                                     1500);
            QVERIFY(verifyEnabled(QStringLiteral("vegaFlightOps_btnTakeoff"), false, QStringLiteral("Takeoff stale HB")));
            QVERIFY(verifyEnabled(QStringLiteral("vegaFlightOps_btnLand"), false, QStringLiteral("Land stale HB")));
            QVERIFY(verifyEnabled(QStringLiteral("vegaFlightOps_btnRtl"), false, QStringLiteral("RTL stale HB")));
            QVERIFY(rowValue(QStringLiteral("vegaFlightOps_landReasonRow"))
                        .contains(QStringLiteral("HEARTBEAT stale")));
            if (capabilities->flightTerminationSupported()) {
                QVERIFY(verifyEnabled(QStringLiteral("vegaFlightOps_btnAbort"), true,
                                      QStringLiteral("Abort on stale HB")));
                QVERIFY(rowValue(QStringLiteral("vegaFlightOps_abortReasonRow"))
                            .contains(QStringLiteral("stale HEARTBEAT")));
            }
        });
}

void VEGAVehicleConfigUITest::_testVegaSummaryAuditAndLayoutsUI()
{
    runWithMockLink(
        [] { return MockLink::startVegaAriesMockLink(); },
        [&](QPointer<MockLink> mockLink, Vehicle* vehicle) {
            QVERIFY(vehicle);
            auto* const autoPilot = qobject_cast<VEGAAutoPilotPlugin*>(vehicle->autopilotPlugin());
            QVERIFY(autoPilot);
            VEGATelemetryModel* const telemetry = autoPilot->telemetry();
            QVERIFY(telemetry);

            navigateToConfigureView();
            if (QTest::currentTestFailed()) {
                return;
            }
            QVERIFY(clickButtonScrolled(QStringLiteral("vegaConfig_nav_summary"),
                                        QStringLiteral("vegaConfig_navFlickable")));
            QVERIFY(findVisibleItem(_rootItem, QStringLiteral("vegaSummary_root"), 3000));

            // Suspend periodic telemetry after Summary loads so offscreen rendering cannot trip commLost.
            mockLink->setVegaTelemetrySuspended(true);
            const uint8_t sysId = static_cast<uint8_t>(vehicle->id());
            const uint8_t compId = static_cast<uint8_t>(vehicle->defaultComponentId());

            const auto sendHeartbeat = [&]() {
                mavlink_message_t msg{};
                mavlink_heartbeat_t hb{};
                hb.type = MAV_TYPE_QUADROTOR;
                hb.autopilot = MAV_AUTOPILOT_GENERIC;
                hb.base_mode = MAV_MODE_FLAG_CUSTOM_MODE_ENABLED;
                hb.system_status = MAV_STATE_STANDBY;
                mavlink_msg_heartbeat_encode(sysId, compId, &msg, &hb);
                emit vehicle->mavlinkMessageReceived(msg);
            };
            const auto sendSysStatus = [&](uint16_t errComm, uint16_t spiSdErr) {
                mavlink_message_t msg{};
                mavlink_sys_status_t sys{};
                sys.voltage_battery = 11850;
                sys.current_battery = -1;
                sys.battery_remaining = -1;
                sys.errors_comm = errComm;
                sys.errors_count2 = spiSdErr;
                mavlink_msg_sys_status_encode(sysId, compId, &msg, &sys);
                emit vehicle->mavlinkMessageReceived(msg);
            };
            const auto sendNvf = [&](const char* name, float value) {
                mavlink_message_t msg{};
                mavlink_named_value_float_t nvf{};
                std::memcpy(nvf.name, name, std::min(std::strlen(name), sizeof(nvf.name)));
                nvf.value = value;
                mavlink_msg_named_value_float_encode(sysId, compId, &msg, &nvf);
                emit vehicle->mavlinkMessageReceived(msg);
            };
            const auto sendNvi = [&](const char* name, int32_t value) {
                mavlink_message_t msg{};
                mavlink_named_value_int_t nvi{};
                std::memcpy(nvi.name, name, std::min(std::strlen(name), sizeof(nvi.name)));
                nvi.value = value;
                mavlink_msg_named_value_int_encode(sysId, compId, &msg, &nvi);
                emit vehicle->mavlinkMessageReceived(msg);
            };
            const auto textOf = [&](const QString& objName) {
                QQuickItem* const item = findVisibleItemScrolled(objName, QStringLiteral("vegaSummary_root"));
                return item ? item->property("text").toString() : QString();
            };

            // 1. Live identity, health, storage, and comms metrics
            // Use a generous stale window while scrolling slow offscreen QML rows; step 3 tests staleness explicitly.
            telemetry->setStaleTimeoutMs(15000);
            sendHeartbeat();
            sendSysStatus(2, 1);
            sendNvf("SYS_HLTH", 0.0f);
            sendNvf("RAM_PCT", 61.5f);
            sendNvf("TASK_MAX", 420.0f);
            sendNvf("RX_ERR", 4.0f);
            sendNvf("RX_OVF", 1.0f);
            sendNvi("SD_STATUS", 1);
            sendNvi("STOR_SEQ", 7);
            sendNvi("PREARM_MSK", static_cast<int32_t>(1U << 15));
            QTRY_VERIFY_WITH_TIMEOUT(telemetry->heartbeatFresh() && telemetry->ramPctValid() &&
                                         telemetry->taskMaxValid() && telemetry->sdStatusValid() &&
                                         telemetry->prearmMaskValid(),
                                     TestTimeout::mediumMs());

            QVERIFY(textOf(QStringLiteral("vegaSummary_boardIdValue")).contains(QStringLiteral("Not provided")));
            QVERIFY(textOf(QStringLiteral("vegaSummary_mavIdsValue")).contains(QStringLiteral("Sys")));
            QVERIFY(textOf(QStringLiteral("vegaSummary_ramValue")).contains(QStringLiteral("61.5%")));
            QVERIFY(textOf(QStringLiteral("vegaSummary_taskMaxValue")).contains(QStringLiteral("420")));
            QVERIFY(textOf(QStringLiteral("vegaSummary_sdStatusValue")).contains(QStringLiteral("Ready")));
            QVERIFY(textOf(QStringLiteral("vegaSummary_spiSdErrValue")) == QStringLiteral("1"));
            QVERIFY(textOf(QStringLiteral("vegaSummary_storSeqValue")).contains(QStringLiteral("seq 7")));
            QVERIFY(textOf(QStringLiteral("vegaSummary_rxErrValue")) == QStringLiteral("4"));
            QVERIFY(textOf(QStringLiteral("vegaSummary_rxOvfValue")) == QStringLiteral("1"));
            QVERIFY(textOf(QStringLiteral("vegaSummary_txDropsValue")).contains(QStringLiteral("2")));
            QVERIFY(textOf(QStringLiteral("vegaSummary_readinessValue")) == QStringLiteral("Not ready"));

            // 2. Responsive layout verification (and optional screenshot capture) at 1366x768, 1600x900, 1920x1080
            const QString captureDir = qEnvironmentVariable("QGC_VEGA_SUMMARY_CAPTURE_DIR");
            if (!captureDir.isEmpty()) {
                QVERIFY(QDir().mkpath(captureDir));
            }
            for (const QSize size : {QSize(1366, 768), QSize(1600, 900), QSize(1920, 1080)}) {
                _window->resize(size);
                QTRY_COMPARE_WITH_TIMEOUT(_window->size(), size, TestTimeout::mediumMs());
                QQuickItem* const page = findVisibleItem(_rootItem, QStringLiteral("vegaSummary_root"), 3000);
                QVERIFY(page && page->width() > 0 && page->height() > 0);
                if (!captureDir.isEmpty()) {
                    QSignalSpy rendered(_window, &QQuickWindow::frameSwapped);
                    _window->update();
                    QVERIFY(rendered.wait(TestTimeout::mediumMs()));
                    const QImage image = _window->grabWindow();
                    QVERIFY(!image.isNull());
                    const QString file = QStringLiteral("%1/summary-%2x%3.png")
                                             .arg(captureDir)
                                             .arg(size.width())
                                             .arg(size.height());
                    QVERIFY2(image.save(file), qPrintable(file));
                }
            }

            // 3. Stale HEARTBEAT drops readiness to "Telemetry unavailable" and blocks mode/arm
            telemetry->setStaleTimeoutMs(180);
            QTRY_VERIFY_WITH_TIMEOUT(([&]() {
                                         sendSysStatus(2, 1);
                                         telemetry->evaluateStaleness();
                                         return !telemetry->heartbeatFresh();
                                     })(),
                                     1500);
            QVERIFY(textOf(QStringLiteral("vegaSummary_readinessValue")) == QStringLiteral("Telemetry unavailable"));
            QVERIFY(textOf(QStringLiteral("vegaSummary_heartbeatValue")).contains(QStringLiteral("HB stale")));
            QVERIFY(verifyEnabled(QStringLiteral("vegaSummary_armButton"), false,
                                  QStringLiteral("Summary Arm on stale HB")));
            QVERIFY(verifyEnabled(QStringLiteral("vegaSummary_modeCombo"), false,
                                  QStringLiteral("Summary Mode on stale HB")));

            // 4. Fresh HEARTBEAT restores heartbeat row
            sendHeartbeat();
            QTRY_VERIFY_WITH_TIMEOUT(telemetry->heartbeatFresh(), TestTimeout::mediumMs());
            QVERIFY(textOf(QStringLiteral("vegaSummary_heartbeatValue")).contains(QStringLiteral("HB fresh")));

            // 5. Full telemetry expiration surfaces "Unavailable" instead of stale zeroes
            QTRY_VERIFY_WITH_TIMEOUT(([&]() {
                                         telemetry->evaluateStaleness();
                                         return telemetry->telemetryStale();
                                     })(),
                                     1500);
            QVERIFY(textOf(QStringLiteral("vegaSummary_sdStatusValue")) == QStringLiteral("Unavailable"));
            QVERIFY(textOf(QStringLiteral("vegaSummary_rxErrValue")) == QStringLiteral("Unavailable"));
            QVERIFY(textOf(QStringLiteral("vegaSummary_rxOvfValue")) == QStringLiteral("Unavailable"));
            QVERIFY(textOf(QStringLiteral("vegaSummary_txDropsValue")) == QStringLiteral("Unavailable"));
        });
}

void VEGAVehicleConfigUITest::_testVegaPhase5FlightIntelligenceUI()
{
    runWithMockLink(
        [] { return MockLink::startVegaAriesMockLink(); },
        [&](QPointer<MockLink> mockLink, Vehicle* vehicle) {
            QVERIFY(vehicle);
            auto* const autoPilot = qobject_cast<VEGAAutoPilotPlugin*>(vehicle->autopilotPlugin());
            QVERIFY(autoPilot);
            VEGATelemetryModel* const telemetry = autoPilot->telemetry();
            VEGASessionAnalytics* const analytics = autoPilot->analytics();
            VEGADiagnosticsModel* const diagnostics = autoPilot->diagnostics();
            VEGATelemetryLogAnalyzer* const logAnalyzer = autoPilot->logAnalyzer();
            QVERIFY(telemetry && analytics && diagnostics && logAnalyzer);

            mockLink->setVegaBatteryVoltageMv(11850);
            mockLink->setVegaGnssFix(GPS_FIX_TYPE_3D_FIX, 10, 37.4220, -122.0841, 45.0, 3.5);
            mockLink->setVegaBaroReadings(1010.0f, 40.0f, 4.0f);
            mockLink->emitVegaTelemetryBurst();
            QTRY_VERIFY_WITH_TIMEOUT(telemetry->gnssFixValid() && telemetry->groundSpeedValid(),
                                     TestTimeout::mediumMs());

            analytics->resetSession();
            analytics->sampleNow();
            QVERIFY(analytics->groundSpeedMeasured());
            QTRY_COMPARE_WITH_TIMEOUT(diagnostics->diagnosticCount(), 9, TestTimeout::mediumMs());
            QVERIFY(diagnostics->eventCount() >= 1);

            navigateToConfigureView();
            if (QTest::currentTestFailed()) {
                return;
            }

            QVERIFY(clickButtonScrolled(QStringLiteral("vegaConfig_nav_intelligence"),
                                        QStringLiteral("vegaConfig_navFlickable")));
            QVERIFY(findVisibleItem(_rootItem, QStringLiteral("vegaIntel_root"), 3000));
            QVERIFY(
                findVisibleItemScrolled(QStringLiteral("vegaIntel_analyticsCard"), QStringLiteral("vegaIntel_root")));

            // 1. Session analytics renders measured speed and the calculated summary
            QQuickItem* const speedRow =
                findVisibleItemScrolled(QStringLiteral("vegaIntel_speedRow"), QStringLiteral("vegaIntel_root"));
            QVERIFY(speedRow);
            QQuickItem* const summaryText =
                findVisibleItemScrolled(QStringLiteral("vegaIntel_summaryText"), QStringLiteral("vegaIntel_root"));
            QVERIFY(summaryText);
            QVERIFY(summaryText->property("text").toString().contains(QStringLiteral("GNSS ground speed")));
            QVERIFY(summaryText->property("text").toString().contains(QStringLiteral("calculated")));

            // 2. Diagnostics render every identifier with an evidence classification
            QQuickItem* const diagCount =
                findVisibleItemScrolled(QStringLiteral("vegaIntel_diagCount"), QStringLiteral("vegaIntel_root"));
            QVERIFY(diagCount);
            QVERIFY(diagCount->property("text").toString().contains(QStringLiteral("9 diagnostic")));
            QQuickItem* const diagList =
                findVisibleItemScrolled(QStringLiteral("vegaIntel_diagList"), QStringLiteral("vegaIntel_root"));
            QVERIFY(diagList);
            QVERIFY(diagList->childItems().size() > 0);

            // 3. Sensor / GNSS health & runtime scheduler/link cards
            QVERIFY(
                findVisibleItemScrolled(QStringLiteral("vegaIntel_unavailableRow"), QStringLiteral("vegaIntel_root")));
            QVERIFY(findVisibleItemScrolled(QStringLiteral("vegaIntel_runtimeCard"), QStringLiteral("vegaIntel_root")));
            QVERIFY(
                findVisibleItemScrolled(QStringLiteral("vegaIntel_onboardLogBadge"), QStringLiteral("vegaIntel_root")));

            // 4. Event timeline renders and can be cleared
            QQuickItem* const eventCount =
                findVisibleItemScrolled(QStringLiteral("vegaIntel_eventCount"), QStringLiteral("vegaIntel_root"));
            QVERIFY(eventCount);
            QVERIFY(eventCount->property("text").toString().contains(QStringLiteral("event")));
            QVERIFY(clickButtonScrolled(QStringLiteral("vegaIntel_clearEventsBtn"), QStringLiteral("vegaIntel_root")));
            QTRY_COMPARE_WITH_TIMEOUT(diagnostics->eventCount(), 0, TestTimeout::mediumMs());

            // 5. Unsupported log data surfaces an explicit error instead of a fabricated summary
            QVERIFY(!logAnalyzer->analyzeFile(QStringLiteral("C:/vega/does-not-exist.tlog")));
            QQuickItem* const logError =
                findVisibleItemScrolled(QStringLiteral("vegaIntel_logError"), QStringLiteral("vegaIntel_root"));
            QVERIFY(logError);
            QVERIFY(logError->property("text").toString().contains(QStringLiteral("Unable to open")));
        });
}
