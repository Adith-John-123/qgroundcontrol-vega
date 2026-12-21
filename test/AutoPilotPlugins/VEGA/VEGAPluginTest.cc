#include "VEGAPluginTest.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>

#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QPointer>
#include <QtCore/QRegularExpression>
#include <QtCore/QTemporaryDir>
#include <QtCore/QtEndian>
#include <QtTest/QSignalSpy>
#include <QtTest/QTest>

#include "AutoPilotPlugin.h"
#include "Fact.h"
#include "FirmwarePlugin.h"
#include "Generic/GenericAutoPilotPlugin.h"
#include "MAVLinkLib.h"
#include "MissionManager.h"
#include "MockLink.h"
#include "ParameterManager.h"
#include "PlanMasterController.h"
#include "VEGAAutoPilotPlugin.h"
#include "VEGACalibrationController.h"
#include "VEGACapabilityModel.h"
#include "VEGADiagnosticsModel.h"
#include "VEGAFirmwarePlugin.h"
#include "VEGAFlasherController.h"
#include "VEGAMotorController.h"
#include "VEGAOnboardLogController.h"
#include "VEGAParameterController.h"
#include "VEGASessionAnalytics.h"
#include "VEGATelemetryLogAnalyzer.h"
#include "VEGATelemetryModel.h"
#include "VEGATuningController.h"
#include "Vehicle.h"
#include "VehicleReadiness.h"
#include "VehicleSupports.h"

UT_REGISTER_TEST(VEGAPluginTest, TestLabel::Integration, TestLabel::Vehicle)

namespace {

bool vegaPhase5AppendTlogRecord(QFile& file, quint64 timestampUs, const mavlink_message_t& message)
{
    uint8_t buffer[MAVLINK_MAX_PACKET_LEN];
    const uint16_t length = mavlink_msg_to_send_buffer(buffer, &message);

    QByteArray record;
    record.resize(static_cast<qsizetype>(sizeof(quint64)) + length);
    qToBigEndian(timestampUs, reinterpret_cast<uint8_t*>(record.data()));
    std::memcpy(record.data() + sizeof(quint64), buffer, length);

    return file.write(record) == record.size();
}

struct FirmwareParamTruth
{
    int index;
    const char* name;
    qint32 defaultValue;
    qint32 minValue;
    qint32 maxValue;
    bool readOnly;
};

// Independent ground-truth mirror of VEGA ARIES firmware tables
// (comms/sensor_compat.c, common/board.h, sensors/sensor_filter.h, comms/frame_config.h).
constexpr std::array<FirmwareParamTruth, 168> kFirmwareParamTruth = {{
    {0, "GYRO_BIAS_X_MDPS", 0, -250000, 250000, false},
    {1, "GYRO_BIAS_Y_MDPS", 0, -250000, 250000, false},
    {2, "GYRO_BIAS_Z_MDPS", 0, -250000, 250000, false},
    {3, "ACCEL_BIAS_X_MG", 0, -2000, 2000, false},
    {4, "ACCEL_BIAS_Y_MG", 0, -2000, 2000, false},
    {5, "ACCEL_BIAS_Z_MG", 0, -2000, 2000, false},
    {6, "BARO_BASE_PA", 101325, 30000, 120000, false},
    {7, "CAL_SCHEMA", 1, 1, 1, true},
    {8, "MAG_SUPPORTED", 0, 0, 0, true},
    {9, "CAL_VOLATILE", 0, 0, 1, true},
    {10, "IMU_ACC_ALPHA", 8192, 1, 32768, false},
    {11, "IMU_GYR_ALPHA", 16384, 1, 32768, false},
    {12, "IMU_TMP_ALPHA", 4096, 1, 32768, false},
    {13, "IMU_ACC_MEDIAN", 0, 0, 1, false},
    {14, "IMU_GYR_MEDIAN", 0, 0, 1, false},
    {15, "IMU_ACC_MAX_MG", 4000, 500, 8000, false},
    {16, "IMU_GYR_MAX_MDPS", 300000, 1000, 500000, false},
    {17, "IMU_ACC_MAX_STEP", 0, 0, 4000, false},
    {18, "IMU_GYR_MAX_STEP", 0, 0, 300000, false},
    {19, "IMU_WARMUP", 4, 1, 64, false},
    {20, "IMU_BAD_MAX", 3, 1, 20, false},
    {21, "BARO_P_ALPHA", 6554, 1, 32768, false},
    {22, "BARO_T_ALPHA", 4096, 1, 32768, false},
    {23, "BARO_P_MEDIAN", 1, 0, 1, false},
    {24, "BARO_MIN_PA", 30000, 30000, 120000, false},
    {25, "BARO_MAX_PA", 120000, 30000, 120000, false},
    {26, "BARO_MAX_STEP_PA", 0, 0, 120000, false},
    {27, "BARO_WARMUP", 4, 1, 64, false},
    {28, "BARO_BAD_MAX", 3, 1, 20, false},
    {29, "SYS_CLK_HZ", 100000000, 100000000, 100000000, true},
    {30, "PERIPH_CLK_HZ", 100000000, 100000000, 100000000, true},
    {31, "CONSOLE_BAUD", 115200, 115200, 115200, true},
    {32, "MAVLINK_UART", 0, 0, 0, true},
    {33, "MAVLINK_BAUD", 115200, 115200, 115200, true},
    {34, "RC_UART", 2, 2, 2, true},
    {35, "RC_BAUD", 57600, 57600, 57600, true},
    {36, "RC_ENABLE", 0, 0, 1, true},
    {37, "GNSS_UART", 1, -1, 1, true},
    {38, "GNSS_BAUD", 9600, 9600, 9600, true},
    {39, "I2C_BUS", 1, 1, 1, true},
    {40, "I2C_HZ", 100000, 100000, 100000, true},
    {41, "LED_GPIO", 22, 22, 22, true},
    {42, "LOOP_PERIOD_US", 5000, 5000, 5000, true},
    {43, "LED_BLINK_MS", 500, 500, 500, true},
    {44, "BARO_POLL_MS", 50, 50, 50, true},
    {45, "ADC_POLL_MS", 50, 50, 50, true},
    {46, "HEALTH_POLL_MS", 50, 50, 50, true},
    {47, "IMU_CAL_SAMPLES", 50, 50, 50, true},
    {48, "BARO_CAL_SAMPLES", 10, 10, 10, true},
    {49, "GNSS_POLL_BYTES", 256, 256, 256, true},
    {50, "FRAME_CLASS", 1, 1, 1, false},
    {51, "FRAME_TYPE", 1, 0, 1, false},
    {52, "IMU_POLL_MS", 20, 5, 100, false},
    {53, "IMU_ERR_BACKOFF", 100, 10, 1000, false},
    {54, "IMU_DLPF_CFG", 0, 0, 6, false},
    {55, "IMU_GYRO_FSR", 0, 0, 3, false},
    {56, "IMU_ACCEL_FSR", 0, 0, 3, false},
    {57, "IMU_SMPLRT_DIV", 7, 0, 255, false},
    {58, "ATT_KP_MP", 1000, 0, 10000, false},
    {59, "ATT_KI_MP", 100, 0, 5000, false},
    {60, "ATT_ACC_MIN_MG", 700, 100, 950, false},
    {61, "ATT_ACC_MAX_MG", 1300, 1050, 3000, false},
    {62, "ATT_INT_MRAD", 250, 0, 2000, false},
    {63, "ATT_MAX_GYR_DPS", 300, 50, 2500, false},
    {64, "ATT_MAX_ACC_G", 4, 2, 20, false},
    {65, "GNSS_ACT_TO_MS", 5000, 500, 30000, false},
    {66, "GNSS_STALE_MS", 3000, 500, 30000, false},
    {67, "GNSS_MIN_SATS", 0, 0, 30, false},
    {68, "GNSS_MAX_HDOP", 0, 0, 9999, false},
    {69, "BATT_ADC_FS_MV", 13200, 3300, 33000, false},
    {70, "BATT_PRES_MV", 500, 0, 5000, false},
    {71, "BATT_WARN_LO_MV", 10500, 3000, 28000, false},
    {72, "BATT_CRIT_LO_MV", 9900, 3000, 28000, false},
    {73, "BATT_WARN_HI_MV", 12750, 3300, 33000, false},
    {74, "BATT_CRIT_HI_MV", 13050, 3300, 33000, false},
    {75, "BATT_MAX_DV_MV", 400, 0, 5000, false},
    {76, "BATT_RIPPLE_MV", 600, 0, 5000, false},
    {77, "CPU_WARN_PM", 750, 100, 990, false},
    {78, "CPU_CRIT_PM", 900, 100, 1000, false},
    {79, "TEMP_WARN_HI_C", 6500, 0, 12000, false},
    {80, "TEMP_CRIT_HI_C", 8000, 0, 12500, false},
    {81, "TEMP_WARN_LO_C", 500, -4000, 5000, false},
    {82, "TEMP_CRIT_LO_C", 0, -4000, 5000, false},
    {83, "MEM_WARN_PM", 800, 100, 990, false},
    {84, "MEM_CRIT_PM", 920, 100, 1000, false},
    {85, "STK_WARN_PM", 750, 100, 990, false},
    {86, "STK_CRIT_PM", 900, 100, 1000, false},
    {87, "LOOP_CRIT_MISS", 10, 1, 1000, false},
    {88, "PID_ROLL_KP_MP", 10, 0, 50000, false},
    {89, "PID_ROLL_KI_MP", 0, 0, 50000, false},
    {90, "PID_ROLL_KD_MP", 3, 0, 50000, false},
    {91, "PID_PITCH_KP_MP", 10, 0, 50000, false},
    {92, "PID_PITCH_KI_MP", 0, 0, 50000, false},
    {93, "PID_PITCH_KD_MP", 3, 0, 50000, false},
    {94, "PID_YAW_KP_MP", 10, 0, 50000, false},
    {95, "PID_YAW_KI_MP", 0, 0, 50000, false},
    {96, "PID_YAW_KD_MP", 3, 0, 50000, false},
    {97, "MIX_IDLE_US", 1000, 900, 1200, false},
    {98, "MIX_MIN_US", 1100, 1000, 1400, false},
    {99, "MIX_MAX_US", 1900, 1500, 2100, false},
    {100, "MAV_SYS_ID", 1, 1, 1, true},
    {101, "MAV_COMP_ID", 1, 1, 1, true},
    {102, "MAV_MAX_PAYLOAD", 128, 128, 128, true},
    {103, "PWM_OPERATIONAL", 0, 0, 1, true},
    {104, "RC_PROTO_CAP", 0, 0, 2, true},
    {105, "MOTOR_ENABLE", 0, 0, 1, false},
    {106, "MOTOR_PWM_HZ", 50, 50, 400, false},
    {107, "MOTOR_MAP", 12816, 0, 30583, false},
    {108, "RC_MAP_ROLL", 1, 0, 16, false},
    {109, "RC_MAP_PITCH", 2, 0, 16, false},
    {110, "RC_MAP_THROTTLE", 3, 0, 16, false},
    {111, "RC_MAP_YAW", 4, 0, 16, false},
    {112, "RC_MAP_ARM", 0, 0, 16, false},
    {113, "RC_MAP_MODE", 0, 0, 16, false},
    {114, "STOR_SEQ", 0, 0, 16777215, true},
    {115, "BRD_ROT", 0, 0, 42, false},
    {116, "TRIM_ROLL_MDEG", 0, -15000, 15000, false},
    {117, "TRIM_PITCH_MDEG", 0, -15000, 15000, false},
    {118, "ACC_SCL_X_MP", 1000, 800, 1200, false},
    {119, "ACC_SCL_Y_MP", 1000, 800, 1200, false},
    {120, "ACC_SCL_Z_MP", 1000, 800, 1200, false},
    {121, "RC1_MIN", 1000, 800, 1450, false},
    {122, "RC1_MAX", 2000, 1550, 2200, false},
    {123, "RC1_TRIM", 1500, 1200, 1800, false},
    {124, "RC1_REV", 0, 0, 1, false},
    {125, "RC2_MIN", 1000, 800, 1450, false},
    {126, "RC2_MAX", 2000, 1550, 2200, false},
    {127, "RC2_TRIM", 1500, 1200, 1800, false},
    {128, "RC2_REV", 0, 0, 1, false},
    {129, "RC3_MIN", 1000, 800, 1450, false},
    {130, "RC3_MAX", 2000, 1550, 2200, false},
    {131, "RC3_TRIM", 1500, 1200, 1800, false},
    {132, "RC3_REV", 0, 0, 1, false},
    {133, "RC4_MIN", 1000, 800, 1450, false},
    {134, "RC4_MAX", 2000, 1550, 2200, false},
    {135, "RC4_TRIM", 1500, 1200, 1800, false},
    {136, "RC4_REV", 0, 0, 1, false},
    {137, "RC_DEADZONE_US", 15, 0, 100, false},
    {138, "MODE_CH", 5, 0, 16, false},
    {139, "MODE_SLOT1", 0, 0, 8, false},
    {140, "MODE_SLOT2", 0, 0, 8, false},
    {141, "MODE_SLOT3", 1, 0, 8, false},
    {142, "MODE_SLOT4", 2, 0, 8, false},
    {143, "MODE_SLOT5", 3, 0, 8, false},
    {144, "MODE_SLOT6", 4, 0, 8, false},
    {145, "BATT_CELLS", 3, 1, 6, false},
    {146, "BATT_FS_LOW_ACT", 1, 0, 3, false},
    {147, "BATT_FS_CRT_ACT", 2, 0, 4, false},
    {148, "FS_RC_MS", 1000, 200, 10000, false},
    {149, "FS_RC_ACT", 3, 0, 4, false},
    {150, "FS_GCS_MS", 5000, 0, 30000, false},
    {151, "FS_GCS_ACT", 0, 0, 3, false},
    {152, "FENCE_ENABLE", 0, 0, 1, false},
    {153, "FENCE_ALT_M", 50, 5, 500, false},
    {154, "FENCE_RAD_M", 100, 10, 2000, false},
    {155, "FENCE_ACT", 2, 0, 3, false},
    {156, "MOT_SPIN_ARM", 70, 0, 250, false},
    {157, "MOT_TEST_MAX_PCT", 20, 1, 25, false},
    {158, "ARM_CHK_MASK", 65535, 0, 65535, false},
    {159, "PID_SUPPORTED", 1, 0, 1, true},
    {160, "FLIGHT_UNLOCK", 0, 0, 1, false},
    {161, "RAT_RLL_IMAX", 500, 0, 5000, false},
    {162, "RAT_PIT_IMAX", 500, 0, 5000, false},
    {163, "RAT_YAW_IMAX", 500, 0, 5000, false},
    {164, "ANG_RLL_P_MP", 4500, 500, 15000, false},
    {165, "ANG_PIT_P_MP", 4500, 500, 15000, false},
    {166, "ANG_YAW_P_MP", 3000, 500, 15000, false},
    {167, "DTERM_LPF_HZ", 30, 5, 100, false},
}};

bool isReadOnlyInVegaUi(const FirmwareParamTruth& truth)
{
    return truth.readOnly;
}

float makeRawFloatBitsFromInt32(qint32 intBits)
{
    float out = 0.0f;
    static_assert(sizeof(out) == sizeof(intBits));
    std::memcpy(&out, &intBits, sizeof(out));
    return out;
}

qint32 extractRawInt32BitsFromFloat(float value)
{
    qint32 bits = 0;
    static_assert(sizeof(bits) == sizeof(value));
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

}  // namespace

void VEGAPluginTest::_testCustomVersionDetection()
{
    // Confirmed VEGA ARIES custom firmware strings
    QVERIFY(VEGAFirmwarePlugin::isVegaCustomVersion(QStringLiteral("ARIES020")));
    QVERIFY(VEGAFirmwarePlugin::isVegaCustomVersion(QStringLiteral("ARIES021")));
    QVERIFY(VEGAFirmwarePlugin::isVegaCustomVersion(QStringLiteral("ARIES999")));

    // Non-VEGA, malformed, or partial strings must never match
    QVERIFY(!VEGAFirmwarePlugin::isVegaCustomVersion(QString()));
    QVERIFY(!VEGAFirmwarePlugin::isVegaCustomVersion(QStringLiteral("")));
    QVERIFY(!VEGAFirmwarePlugin::isVegaCustomVersion(QStringLiteral("0.0.0")));
    QVERIFY(!VEGAFirmwarePlugin::isVegaCustomVersion(QStringLiteral("ARIES")));
    QVERIFY(!VEGAFirmwarePlugin::isVegaCustomVersion(QStringLiteral("ARIES02")));
    QVERIFY(!VEGAFirmwarePlugin::isVegaCustomVersion(QStringLiteral("ARIES0200")));
    QVERIFY(!VEGAFirmwarePlugin::isVegaCustomVersion(QStringLiteral("aries020")));
    QVERIFY(!VEGAFirmwarePlugin::isVegaCustomVersion(QStringLiteral("PX4")));
    QVERIFY(!VEGAFirmwarePlugin::isVegaCustomVersion(QStringLiteral("ArduPilot")));
}

void VEGAPluginTest::_testGenericAutopilotNotHijacked()
{
    ignoreLogMessage("ComponentInformation.RequestMetaDataTypeStateMachine", QtWarningMsg,
                     QRegularExpression(QStringLiteral("COMP_METADATA_TYPE_GENERAL : failed to load metadata")));
    _connectMockLink(MAV_AUTOPILOT_GENERIC);
    QVERIFY(_vehicle);

    QCOMPARE(_vehicle->firmwareType(), MAV_AUTOPILOT_GENERIC);
    QVERIFY(!_vehicle->vegaFirmware());
    QVERIFY(_vehicle->firmwareTypeString() != QStringLiteral("VEGA ARIES"));
    QVERIFY(qobject_cast<VEGAFirmwarePlugin*>(_vehicle->firmwarePlugin()) == nullptr);
    QVERIFY(qobject_cast<VEGAAutoPilotPlugin*>(_vehicle->autopilotPlugin()) == nullptr);
    QVERIFY(qobject_cast<GenericAutoPilotPlugin*>(_vehicle->autopilotPlugin()) != nullptr);
}

void VEGAPluginTest::_testVegaAriesIdentificationAndCapabilities()
{
    _connectMockLink(MAV_AUTOPILOT_GENERIC, MockConfiguration::FailNone, MockConfiguration::OptionVegaAries);
    QVERIFY(_vehicle);
    QVERIFY(waitForParametersReady());

    // Genuine identity preservation
    QCOMPARE(_vehicle->firmwareType(), MAV_AUTOPILOT_GENERIC);
    QCOMPARE(_vehicle->vehicleType(), MAV_TYPE_QUADROTOR);
    QVERIFY(_vehicle->vegaFirmware());
    QCOMPARE(_vehicle->firmwareTypeString(), QStringLiteral("VEGA ARIES"));
    QCOMPARE(_vehicle->gitHash(), QStringLiteral("ARIES020"));
    QCOMPARE(_vehicle->firmwareMajorVersion(), 0);
    QCOMPARE(_vehicle->firmwareMinorVersion(), 2);
    QCOMPARE(_vehicle->firmwarePatchVersion(), 0);

    // VEGA plugins and component model attached
    auto* const fwPlugin = qobject_cast<VEGAFirmwarePlugin*>(_vehicle->firmwarePlugin());
    QVERIFY(fwPlugin != nullptr);
    QCOMPARE(fwPlugin->flightModes(_vehicle).size(), 9);
    QCOMPARE(fwPlugin->flightMode(0, 0), QStringLiteral("PreFlight"));
    QVERIFY(fwPlugin->isCapable(_vehicle, FirmwarePlugin::SetFlightModeCapability));
    QVERIFY(fwPlugin->MAV_CMD_DO_SET_MODE_is_supported());

    auto* const autoPilot = qobject_cast<VEGAAutoPilotPlugin*>(_vehicle->autopilotPlugin());
    QVERIFY(autoPilot != nullptr);
    QCOMPARE(autoPilot->vehicleComponents().size(), 8);

    // Verify all 114 VEGA INT32 parameters and metadata enum decoding
    ParameterManager* const paramMgr = _vehicle->parameterManager();
    QVERIFY(paramMgr->parametersReady());
    Fact* const frameClassFact =
        paramMgr->getParameter(ParameterManager::defaultComponentId, QStringLiteral("FRAME_CLASS"));
    Fact* const frameTypeFact =
        paramMgr->getParameter(ParameterManager::defaultComponentId, QStringLiteral("FRAME_TYPE"));
    QVERIFY(frameClassFact != nullptr);
    QVERIFY(frameTypeFact != nullptr);
    QCOMPARE(frameClassFact->rawValue().toInt(), 1);
    QCOMPARE(frameTypeFact->rawValue().toInt(), 1);
    QCOMPARE(frameClassFact->enumOrValueString(), QStringLiteral("Quad"));
    QCOMPARE(frameTypeFact->enumOrValueString(), QStringLiteral("X"));

    // Verify evidence-based capability states (wait for 1Hz SYS_STATUS telemetry)
    VEGACapabilityModel* const caps = autoPilot->capabilities();
    QVERIFY(caps != nullptr);
    QTRY_COMPARE_WITH_TIMEOUT(caps->imuState(), VEGACapabilityModel::CapabilityState::Available,
                              TestTimeout::mediumMs());

    QCOMPARE(caps->connectionState(), VEGACapabilityModel::CapabilityState::Connected);
    QCOMPARE(caps->firmwareIdentityState(), VEGACapabilityModel::CapabilityState::Available);
    QCOMPARE(caps->firmwareIdentityString(), QStringLiteral("ARIES020"));
    QCOMPARE(caps->firmwareVersionString(), QStringLiteral("0.2.0"));

    QCOMPARE(caps->parametersState(), VEGACapabilityModel::CapabilityState::Available);
    QCOMPARE(caps->parameterCount(), 168);
    QCOMPARE(caps->parametersVolatile(), false);

    QCOMPARE(caps->frameParamState(), VEGACapabilityModel::CapabilityState::Available);
    QCOMPARE(caps->frameOperationalState(), VEGACapabilityModel::CapabilityState::NotYetVerified);
    QCOMPARE(caps->frameClassValue(), 1);
    QCOMPARE(caps->frameClassLabel(), QStringLiteral("Quad (1)"));
    QCOMPARE(caps->frameTypeValue(), 1);
    QCOMPARE(caps->frameTypeLabel(), QStringLiteral("X (1)"));

    QCOMPARE(caps->baroState(), VEGACapabilityModel::CapabilityState::Available);
    QCOMPARE(caps->gnssState(), VEGACapabilityModel::CapabilityState::NotDetected);
    QCOMPARE(caps->magState(), VEGACapabilityModel::CapabilityState::Unsupported);
    QCOMPARE(caps->batteryState(), VEGACapabilityModel::CapabilityState::NotDetected);
    QCOMPARE(caps->rcState(), VEGACapabilityModel::CapabilityState::Unsupported);
    QCOMPARE(caps->flightModesState(), VEGACapabilityModel::CapabilityState::Supported);
    QVERIFY(caps->missionFenceSupported());
    QVERIFY(caps->flightTerminationSupported());
    QCOMPARE(caps->motorOutputState(), VEGACapabilityModel::CapabilityState::Available);
    QCOMPARE(caps->armingState(), VEGACapabilityModel::CapabilityState::Supported);
    QCOMPARE(caps->missionState(), VEGACapabilityModel::CapabilityState::Supported);
    QCOMPARE(caps->tuningState(), VEGACapabilityModel::CapabilityState::Available);

    // Verify dynamic reactivity when FRAME_TYPE changes from X (1) to Plus (0)
    // Wait for vehicle read-back confirmation and pending write completion before link teardown.
    QSignalSpy vehicleUpdatedSpy(frameTypeFact, &Fact::vehicleUpdated);
    QVERIFY(vehicleUpdatedSpy.isValid());
    expectAppMessage(QRegularExpression(QStringLiteral("Vehicle reboot required for changes to take effect")));
    frameTypeFact->setRawValue(0);
    QTRY_COMPARE_WITH_TIMEOUT(caps->frameTypeLabel(), QStringLiteral("Plus (0)"), TestTimeout::mediumMs());
    QCOMPARE(caps->frameTypeValue(), 0);
    QTRY_VERIFY_WITH_TIMEOUT((vehicleUpdatedSpy.count() >= 1) && !paramMgr->pendingWrites(), TestTimeout::mediumMs());
    QCoreApplication::processEvents();
    verifyExpectedLogMessage();
}

void VEGAPluginTest::_testParameterMetadataAndMockLinkConsistency()
{
    // 1. Validate VEGAParameterFactMetaData.json against independent firmware truth
    QFile jsonFile(QStringLiteral(":/FirmwarePlugin/VEGA/VEGAParameterFactMetaData.json"));
    QVERIFY2(jsonFile.open(QFile::ReadOnly), "Could not open VEGA metadata JSON resource");
    QJsonParseError jsonErr{};
    const QJsonDocument doc = QJsonDocument::fromJson(jsonFile.readAll(), &jsonErr);
    QVERIFY2(jsonErr.error == QJsonParseError::NoError, qPrintable(jsonErr.errorString()));

    const QJsonArray params = doc.object().value(QStringLiteral("parameters")).toArray();
    QCOMPARE(params.size(), static_cast<int>(kFirmwareParamTruth.size()));

    for (size_t i = 0; i < kFirmwareParamTruth.size(); ++i) {
        const FirmwareParamTruth& truth = kFirmwareParamTruth[i];
        const QJsonObject obj = params.at(static_cast<int>(i)).toObject();
        QCOMPARE(obj.value(QStringLiteral("name")).toString(), QLatin1String(truth.name));
        QCOMPARE(obj.value(QStringLiteral("type")).toString(), QStringLiteral("Int32"));
        QCOMPARE(obj.value(QStringLiteral("decimalPlaces")).toInt(-1), 0);
        QCOMPARE(static_cast<qint32>(obj.value(QStringLiteral("default")).toInteger()), truth.defaultValue);
        QCOMPARE(static_cast<qint32>(obj.value(QStringLiteral("min")).toInteger()), truth.minValue);
        QCOMPARE(static_cast<qint32>(obj.value(QStringLiteral("max")).toInteger()), truth.maxValue);
        QCOMPARE(obj.value(QStringLiteral("readOnly")).toBool(), isReadOnlyInVegaUi(truth));
        QVERIFY(!obj.contains(QStringLiteral("volatile")) || obj.value(QStringLiteral("volatile")).toBool());
    }

    // 2. Validate VegaMockLink.params row count, order, Int32 MAV_PARAM_TYPE (6), and defaults
    QFile mockFile(QStringLiteral(":/MockLink/VegaMockLink.params"));
    QVERIFY2(mockFile.open(QFile::ReadOnly), "Could not open VegaMockLink.params");
    QList<QStringList> rows;
    while (!mockFile.atEnd()) {
        const QString line = QString::fromUtf8(mockFile.readLine()).trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
            continue;
        }
        rows.append(line.split(QLatin1Char('\t')));
    }
    QCOMPARE(rows.size(), static_cast<int>(kFirmwareParamTruth.size()));

    for (size_t i = 0; i < kFirmwareParamTruth.size(); ++i) {
        const FirmwareParamTruth& truth = kFirmwareParamTruth[i];
        const QStringList& cols = rows.at(static_cast<int>(i));
        QCOMPARE(cols.size(), 5);
        QCOMPARE(cols.at(0).toInt(), 1);
        QCOMPARE(cols.at(1).toInt(), 1);
        QCOMPARE(cols.at(2), QLatin1String(truth.name));
        const int expectedMockDefault =
            (QLatin1String(truth.name) == QLatin1String("PWM_OPERATIONAL")) ? 1 : truth.defaultValue;
        QCOMPARE(cols.at(3).toInt(), expectedMockDefault);
        QCOMPARE(cols.at(4).toInt(), static_cast<int>(MAV_PARAM_TYPE_INT32));
    }

    // 3. Connect live VEGA MockLink and confirm VEGAParameterController matches metadata & FactMetaData
    _connectMockLink(MAV_AUTOPILOT_GENERIC, MockConfiguration::FailNone, MockConfiguration::OptionVegaAries);
    QVERIFY(waitForParametersReady());

    auto* const autoPilot = qobject_cast<VEGAAutoPilotPlugin*>(_vehicle->autopilotPlugin());
    QVERIFY(autoPilot);
    VEGAParameterController* const ctrl = autoPilot->parameterController();
    QVERIFY(ctrl);
    QCOMPARE(ctrl->expectedCount(), 168);
    QCOMPARE(ctrl->loadedCount(), 168);
    QCOMPARE(ctrl->missingCount(), 0);
    QCOMPARE(ctrl->readState(), VEGAParameterController::ReadState::Loaded);

    ParameterManager* const paramMgr = _vehicle->parameterManager();
    for (const FirmwareParamTruth& truth : kFirmwareParamTruth) {
        const QString name = QLatin1String(truth.name);
        VEGAParameterEntry* const entry = ctrl->entryForName(name);
        QVERIFY2(entry != nullptr, truth.name);
        QVERIFY(entry->presentOnVehicle());
        QCOMPARE(entry->index(), truth.index);
        const int expectedRuntimeVal = (name == QLatin1String("PWM_OPERATIONAL")) ? 1 : truth.defaultValue;
        QCOMPARE(entry->confirmedValue(), expectedRuntimeVal);
        QCOMPARE(entry->defaultValue(), truth.defaultValue);
        QCOMPARE(entry->minValue(), truth.minValue);
        QCOMPARE(entry->maxValue(), truth.maxValue);
        QCOMPARE(entry->readOnly(), isReadOnlyInVegaUi(truth));

        Fact* const fact = paramMgr->getParameter(ParameterManager::defaultComponentId, name);
        QVERIFY(fact != nullptr);
        QCOMPARE(fact->type(), FactMetaData::valueTypeInt32);
        QCOMPARE(fact->rawValue().toInt(), expectedRuntimeVal);
        QCOMPARE(fact->metaData()->readOnly(), isReadOnlyInVegaUi(truth));
    }

    // Verify discrete enum metadata ("values") and confirmedDisplayValue formatting
    VEGAParameterEntry* const frameTypeEntry = ctrl->entryForName(QStringLiteral("FRAME_TYPE"));
    QVERIFY(frameTypeEntry != nullptr);
    QVERIFY(frameTypeEntry->hasEnumValues());
    QCOMPARE(frameTypeEntry->enumOptions().size(), 2);
    QCOMPARE(frameTypeEntry->confirmedDisplayValue(), QStringLiteral("X (1)"));

    VEGAParameterEntry* const frameClassEntry = ctrl->entryForName(QStringLiteral("FRAME_CLASS"));
    QVERIFY(frameClassEntry != nullptr);
    QVERIFY(frameClassEntry->hasEnumValues());
    QCOMPARE(frameClassEntry->enumOptions().size(), 1);
    QCOMPARE(frameClassEntry->confirmedDisplayValue(), QStringLiteral("Quad (1)"));

    VEGAParameterEntry* const imuMedianEntry = ctrl->entryForName(QStringLiteral("IMU_ACC_MEDIAN"));
    QVERIFY(imuMedianEntry != nullptr);
    QVERIFY(imuMedianEntry->hasEnumValues());
    QCOMPARE(imuMedianEntry->enumOptions().size(), 2);
    QCOMPARE(imuMedianEntry->confirmedDisplayValue(), QStringLiteral("Disabled (0)"));

    VEGAParameterEntry* const brdRotEntry = ctrl->entryForName(QStringLiteral("BRD_ROT"));
    QVERIFY(brdRotEntry != nullptr);
    QVERIFY(brdRotEntry->rebootRequired());
    QCOMPARE(brdRotEntry->enumOptions().size(), 12);
    QVERIFY(ctrl->entryForName(QStringLiteral("STOR_SEQ"))->readOnly());

    VEGAParameterEntry* const imuWarmupEntry = ctrl->entryForName(QStringLiteral("IMU_WARMUP"));
    QVERIFY(imuWarmupEntry != nullptr);
    QVERIFY(!imuWarmupEntry->hasEnumValues());
    QVERIFY(imuWarmupEntry->enumOptions().isEmpty());
    QCOMPARE(imuWarmupEntry->confirmedDisplayValue(), QStringLiteral("4"));
}

void VEGAPluginTest::_testWireEncodingAndDecoding()
{
    // Direct test vectors matching VEGA firmware put_f32((float)val) / get_f32() with MAV_PARAM_TYPE_INT32.
    struct WireVector
    {
        qint32 intVal;
        float expectedWireFloat;
    };

    const std::array<WireVector, 7> vectors = {{
        {0, 0.0f},
        {1, 1.0f},
        {-1, -1.0f},
        {-250000, -250000.0f},
        {100000000, 100000000.0f},
        {16777216, 16777216.0f},
        {-16777216, -16777216.0f},
    }};

    for (const WireVector& vec : vectors) {
        float wireFloat = 0.0f;
        QVERIFY(VEGAFirmwarePlugin::encodeVegaInt32AsFloat(vec.intVal, wireFloat));
        QCOMPARE(wireFloat, vec.expectedWireFloat);

        qint32 decoded = 0;
        QVERIFY(VEGAFirmwarePlugin::decodeVegaFloatEncodedInt32(wireFloat, decoded));
        QCOMPARE(decoded, vec.intVal);

        // Build incoming PARAM_VALUE as real firmware transmits it (IEEE754 float in payload, MAV_PARAM_TYPE_INT32)
        mavlink_message_t incomingMsg{};
        (void) mavlink_msg_param_value_pack_chan(1, MAV_COMP_ID_AUTOPILOT1, 0, &incomingMsg, "SYS_CLK_HZ",
                                                 vec.expectedWireFloat, MAV_PARAM_TYPE_INT32, 114, 29);
        QVERIFY(VEGAFirmwarePlugin::convertIncomingParamValueMessage(&incomingMsg, MAV_COMP_ID_AUTOPILOT1));

        mavlink_param_value_t adaptedIn{};
        mavlink_msg_param_value_decode(&incomingMsg, &adaptedIn);
        QCOMPARE(adaptedIn.param_type, static_cast<uint8_t>(MAV_PARAM_TYPE_INT32));
        QCOMPARE(extractRawInt32BitsFromFloat(adaptedIn.param_value), vec.intVal);

        // Build outgoing PARAM_SET as QGC ParameterManager encodes it (bit-wise int32 union)
        mavlink_message_t outgoingMsg{};
        (void) mavlink_msg_param_set_pack_chan(255, MAV_COMP_ID_MISSIONPLANNER, 0, &outgoingMsg, 1,
                                               MAV_COMP_ID_AUTOPILOT1, "SYS_CLK_HZ",
                                               makeRawFloatBitsFromInt32(vec.intVal), MAV_PARAM_TYPE_INT32);
        QVERIFY(VEGAFirmwarePlugin::convertOutgoingParamSetMessage(&outgoingMsg, 0, MAV_COMP_ID_AUTOPILOT1));

        mavlink_param_set_t adaptedOut{};
        mavlink_msg_param_set_decode(&outgoingMsg, &adaptedOut);
        QCOMPARE(adaptedOut.param_type, static_cast<uint8_t>(MAV_PARAM_TYPE_INT32));
        QCOMPARE(adaptedOut.param_value, vec.expectedWireFloat);
    }

    // Invalid wire floats must be rejected safely without throwing or corrupting output
    qint32 rejectedOut = 42;
    QVERIFY(!VEGAFirmwarePlugin::decodeVegaFloatEncodedInt32(std::numeric_limits<float>::quiet_NaN(), rejectedOut));
    QVERIFY(!VEGAFirmwarePlugin::decodeVegaFloatEncodedInt32(std::numeric_limits<float>::infinity(), rejectedOut));
    QVERIFY(!VEGAFirmwarePlugin::decodeVegaFloatEncodedInt32(-std::numeric_limits<float>::infinity(), rejectedOut));
    QVERIFY(!VEGAFirmwarePlugin::decodeVegaFloatEncodedInt32(1.5f, rejectedOut));
    QVERIFY(!VEGAFirmwarePlugin::decodeVegaFloatEncodedInt32(-0.25f, rejectedOut));
    QVERIFY(!VEGAFirmwarePlugin::decodeVegaFloatEncodedInt32(2147483648.0f, rejectedOut));
    QVERIFY(!VEGAFirmwarePlugin::decodeVegaFloatEncodedInt32(-2147483904.0f, rejectedOut));
    QCOMPARE(rejectedOut, 42);

    qint32 intMinOut = 0;
    QVERIFY(VEGAFirmwarePlugin::decodeVegaFloatEncodedInt32(-2147483648.0f, intMinOut));
    QCOMPARE(intMinOut, std::numeric_limits<qint32>::min());

    // Incoming invalid float-encoded PARAM_VALUE returns false and ignores REAL32 messages
    mavlink_message_t badIncoming{};
    (void) mavlink_msg_param_value_pack_chan(1, MAV_COMP_ID_AUTOPILOT1, 0, &badIncoming, "BARO_POLL_MS", 1.5f,
                                             MAV_PARAM_TYPE_INT32, 114, 44);
    ignoreLogMessage("FirmwarePlugin.VEGAFirmwarePlugin", QtWarningMsg,
                     QRegularExpression(QStringLiteral("Rejected non-exact VEGA float-encoded Int32")));
    QVERIFY(!VEGAFirmwarePlugin::convertIncomingParamValueMessage(&badIncoming, MAV_COMP_ID_AUTOPILOT1));

    mavlink_message_t real32Msg{};
    (void) mavlink_msg_param_value_pack_chan(1, MAV_COMP_ID_AUTOPILOT1, 0, &real32Msg, "SOME_FLOAT", 3.25f,
                                             MAV_PARAM_TYPE_REAL32, 1, 0);
    QVERIFY(!VEGAFirmwarePlugin::convertIncomingParamValueMessage(&real32Msg, MAV_COMP_ID_AUTOPILOT1));
}

void VEGAPluginTest::_testParameterReadLifecycleAndFaults()
{
    // 1. Out-of-order + duplicate packet stream
    _connectMockLink(MAV_AUTOPILOT_GENERIC, MockConfiguration::FailNone, MockConfiguration::OptionVegaAries);
    QVERIFY(waitForParametersReady());

    auto* const autoPilot = qobject_cast<VEGAAutoPilotPlugin*>(_vehicle->autopilotPlugin());
    VEGAParameterController* const ctrl = autoPilot->parameterController();
    QVERIFY(ctrl);

    _mockLink->setVegaOutOfOrderParamStream(true);
    _mockLink->setVegaDuplicateParamStreamIndex(5);
    ctrl->refreshParameters();
    QCOMPARE(ctrl->readState(), VEGAParameterController::ReadState::Loading);

    QTRY_COMPARE_WITH_TIMEOUT(ctrl->readState(), VEGAParameterController::ReadState::Loaded, TestTimeout::mediumMs());
    ignoreLogMessage("API.QGCApplication.AppMessage", QtDebugMsg,
                     QRegularExpression(QStringLiteral("Vehicle reboot required for changes to take effect")));
    QCOMPARE(ctrl->loadedCount(), 168);
    QCOMPARE(ctrl->missingCount(), 0);
    QCOMPARE(ctrl->entryForName(QStringLiteral("SYS_CLK_HZ"))->confirmedValue(), 100000000);
    QCOMPARE(ctrl->entryForName(QStringLiteral("FRAME_TYPE"))->confirmedValue(), 1);
    _disconnectMockLink();

    // 2. Partial/missing parameter -> PartialMissing
    expectLogMessage("FactSystem.ParameterManager", QtWarningMsg,
                     QRegularExpression(QStringLiteral(
                         "The following parameter indices could not be loaded after the maximum number of retries:")));
    expectAppMessage(
        QRegularExpression(QStringLiteral("was unable to retrieve the full set of parameters from vehicle")));
    _connectMockLink(MAV_AUTOPILOT_GENERIC, MockConfiguration::FailMissingParamOnAllRequests,
                     MockConfiguration::OptionVegaAries);
    QVERIFY(waitForParametersReady(TestTimeout::longMs()));

    auto* const partialPlugin = qobject_cast<VEGAAutoPilotPlugin*>(_vehicle->autopilotPlugin());
    VEGAParameterController* const partialCtrl = partialPlugin->parameterController();
    QTRY_COMPARE_WITH_TIMEOUT(partialCtrl->readState(), VEGAParameterController::ReadState::PartialMissing,
                              TestTimeout::mediumMs());
    QCOMPARE(partialCtrl->loadedCount(), 167);
    QCOMPARE(partialCtrl->missingCount(), 1);
    QVERIFY(partialCtrl->missingParameterNames().contains(QStringLiteral("BARO_POLL_MS")));
    QVERIFY(!partialCtrl->entryForName(QStringLiteral("BARO_POLL_MS"))->presentOnVehicle());
    QCoreApplication::processEvents();
    verifyExpectedLogMessage();
    verifyExpectedLogMessage();
    _disconnectMockLink();

    // 3. Initial request timeout (no response to PARAM_REQUEST_LIST)
    _connectMockLink(MAV_AUTOPILOT_GENERIC, MockConfiguration::FailParamNoResponseToRequestList,
                     MockConfiguration::OptionVegaAries);
    QVERIFY(_vehicle);
    auto* const toutPlugin = qobject_cast<VEGAAutoPilotPlugin*>(_vehicle->autopilotPlugin());
    VEGAParameterController* const toutCtrl = toutPlugin->parameterController();
    QTRY_COMPARE_WITH_TIMEOUT(toutCtrl->readState(), VEGAParameterController::ReadState::FailedTimeout,
                              TestTimeout::longMs());
    QCOMPARE(toutCtrl->loadedCount(), 0);

    // 4. Disconnect transition -> Disconnected cleanly
    _disconnectMockLink();
}

void VEGAPluginTest::_testParameterWriteValidationRejectionTimeoutAndReboot()
{
    _connectMockLink(MAV_AUTOPILOT_GENERIC, MockConfiguration::FailNone, MockConfiguration::OptionVegaAries);
    QVERIFY(waitForParametersReady());

    auto* const autoPilot = qobject_cast<VEGAAutoPilotPlugin*>(_vehicle->autopilotPlugin());
    VEGAParameterController* const ctrl = autoPilot->parameterController();
    VEGACapabilityModel* const caps = autoPilot->capabilities();
    ParameterManager* const paramMgr = _vehicle->parameterManager();
    QVERIFY(ctrl && caps && paramMgr);

    // --- A. Local validation rejections (must NOT transmit PARAM_SET or alter confirmedValue) ---
    const int txBefore = _mockLink->receivedMavlinkMessageCount(MAVLINK_MSG_ID_PARAM_SET);

    QVERIFY(!ctrl->applyParameterValue(QStringLiteral("IMU_WARMUP"), QStringLiteral("abc")));
    QVERIFY(!ctrl->entryForName(QStringLiteral("IMU_WARMUP"))->draftValid());

    QVERIFY(!ctrl->applyParameterValue(QStringLiteral("IMU_WARMUP"), QStringLiteral("12.5")));
    QVERIFY(!ctrl->applyParameterValue(QStringLiteral("IMU_WARMUP"), QStringLiteral("")));
    QVERIFY(!ctrl->applyParameterValue(QStringLiteral("IMU_WARMUP"), QStringLiteral("65")));
    QVERIFY(!ctrl->applyParameterValue(QStringLiteral("FRAME_CLASS"), QStringLiteral("2")));
    QVERIFY(!ctrl->applyParameterValue(QStringLiteral("FRAME_TYPE"), QStringLiteral("3")));
    QVERIFY(!ctrl->applyParameterValue(QStringLiteral("BARO_MIN_PA"), QStringLiteral("120000")));
    QVERIFY(!ctrl->applyParameterValue(QStringLiteral("BARO_MAX_PA"), QStringLiteral("30000")));
    QVERIFY(!ctrl->applyParameterValue(QStringLiteral("SYS_CLK_HZ"), QStringLiteral("50000000")));
    QVERIFY(!ctrl->applyParameterValue(QStringLiteral("BARO_POLL_MS"), QStringLiteral("100")));

    QCOMPARE(_mockLink->receivedMavlinkMessageCount(MAVLINK_MSG_ID_PARAM_SET), txBefore);
    QCOMPARE(ctrl->entryForName(QStringLiteral("IMU_WARMUP"))->confirmedValue(), 4);
    ctrl->revertDraft(QStringLiteral("IMU_WARMUP"));
    ctrl->revertDraft(QStringLiteral("BARO_MIN_PA"));
    ctrl->revertDraft(QStringLiteral("BARO_MAX_PA"));

    // --- B. Valid writable parameter update -> confirmed in RAM + mandatory notice ---
    QVERIFY(ctrl->applyParameterValue(QStringLiteral("IMU_WARMUP"), QStringLiteral("12")));
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("IMU_WARMUP"))->writeState(),
                              static_cast<int>(VEGAParameterController::WriteState::WriteConfirmed),
                              TestTimeout::mediumMs());
    QCOMPARE(ctrl->entryForName(QStringLiteral("IMU_WARMUP"))->confirmedValue(), 12);
    QCOMPARE(ctrl->lastBannerMessage(),
             QStringLiteral("Parameter updated in firmware RAM. Save to Flash to persist across reboot."));

    // --- C. Duplicate ACK handled cleanly ---
    _mockLink->setVegaParamSetDuplicateAck(true);
    QVERIFY(ctrl->applyParameterValue(QStringLiteral("BARO_WARMUP"), QStringLiteral("8")));
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("BARO_WARMUP"))->writeState(),
                              static_cast<int>(VEGAParameterController::WriteState::WriteConfirmed),
                              TestTimeout::mediumMs());
    QCOMPARE(ctrl->entryForName(QStringLiteral("BARO_WARMUP"))->confirmedValue(), 8);
    _mockLink->setVegaParamSetDuplicateAck(false);

    // --- D. Wrong-type ACK rejection ---
    _mockLink->setVegaParamSetWrongTypeAck(true);
    ignoreLogMessage("FactSystem.ParameterManager", QtWarningMsg,
                     QRegularExpression(QStringLiteral("QVariant type mismatch on PARAM_VALUE ack")));
    ignoreLogMessage(
        "Utilities.StateMachine.QGCStateMachine", QtWarningMsg,
        QRegularExpression(QStringLiteral("Timeout \"ParameterManager PARAM_SET:WaitForParamResponseState\"")));
    expectAppMessage(QRegularExpression(QStringLiteral("Parameter write failed")));
    QSignalSpy paramSetFailureSpy(paramMgr, &ParameterManager::_paramSetFailure);
    QVERIFY(paramSetFailureSpy.isValid());
    QVERIFY(ctrl->applyParameterValue(QStringLiteral("IMU_BAD_MAX"), QStringLiteral("7")));
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("IMU_BAD_MAX"))->writeState(),
                              static_cast<int>(VEGAParameterController::WriteState::WriteRejected),
                              TestTimeout::mediumMs());
    QCOMPARE(ctrl->entryForName(QStringLiteral("IMU_BAD_MAX"))->confirmedValue(), 3);
    QTRY_VERIFY_WITH_TIMEOUT((paramSetFailureSpy.count() >= 1) && !paramMgr->pendingWrites(), TestTimeout::mediumMs());
    QCoreApplication::processEvents();
    verifyExpectedLogMessage();
    _mockLink->setVegaParamSetWrongTypeAck(false);
    ctrl->revertDraft(QStringLiteral("IMU_BAD_MAX"));

    // --- E. Firmware rejection echoing old value + STATUSTEXT (bypassing local validation) ---
    Fact* const rawFrameTypeFact =
        paramMgr->getParameter(ParameterManager::defaultComponentId, QStringLiteral("FRAME_TYPE"));
    QVERIFY(rawFrameTypeFact);
    paramSetFailureSpy.clear();
    ignoreLogMessage("API.QGCApplication.AppMessage", QtDebugMsg,
                     QRegularExpression(QStringLiteral("Vehicle reboot required for changes to take effect")));
    expectAppMessage(QRegularExpression(QStringLiteral("Parameter write failed")));
    ctrl->setDraftText(QStringLiteral("FRAME_TYPE"), QStringLiteral("0"));
    rawFrameTypeFact->setRawValue(77);
    QTRY_COMPARE_WITH_TIMEOUT(caps->frameTypeValue(), 1, TestTimeout::mediumMs());
    QCOMPARE(ctrl->entryForName(QStringLiteral("FRAME_TYPE"))->confirmedValue(), 1);
    QTRY_VERIFY_WITH_TIMEOUT((paramSetFailureSpy.count() >= 1) && !paramMgr->pendingWrites(), TestTimeout::mediumMs());
    QCoreApplication::processEvents();
    verifyExpectedLogMessage();
    ctrl->revertDraft(QStringLiteral("FRAME_TYPE"));

    // --- F. Pending state + Concurrent write guard + WriteTimedOut + Retry + Late ACK ---
    _mockLink->setParamSetFailureMode(MockLink::FailParamSetNoAck);
    paramSetFailureSpy.clear();
    ignoreLogMessage("API.QGCApplication.AppMessage", QtDebugMsg,
                     QRegularExpression(QStringLiteral("Vehicle reboot required for changes to take effect")));
    expectAppMessage(QRegularExpression(QStringLiteral("Parameter write failed")));
    QVERIFY(ctrl->applyParameterValue(QStringLiteral("BARO_BASE_PA"), QStringLiteral("100500")));
    QCOMPARE(ctrl->entryForName(QStringLiteral("BARO_BASE_PA"))->writeState(),
             static_cast<int>(VEGAParameterController::WriteState::WritePending));
    QCOMPARE(ctrl->entryForName(QStringLiteral("BARO_BASE_PA"))->confirmedValue(), 101325);

    // Concurrent write on another parameter must be blocked cleanly
    QVERIFY(!ctrl->applyParameterValue(QStringLiteral("BARO_BAD_MAX"), QStringLiteral("6")));
    QCOMPARE(ctrl->entryForName(QStringLiteral("BARO_BAD_MAX"))->confirmedValue(), 3);

    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("BARO_BASE_PA"))->writeState(),
                              static_cast<int>(VEGAParameterController::WriteState::WriteTimedOut),
                              TestTimeout::mediumMs());
    QCOMPARE(ctrl->entryForName(QStringLiteral("BARO_BASE_PA"))->confirmedValue(), 101325);
    QTRY_VERIFY_WITH_TIMEOUT((paramSetFailureSpy.count() >= 1) && !ctrl->writeInProgress(), TestTimeout::mediumMs());
    QCoreApplication::processEvents();
    verifyExpectedLogMessage();

    // Retry succeeds once ACK path is restored
    _mockLink->setParamSetFailureMode(MockLink::FailParamSetNone);
    QVERIFY(ctrl->retryWrite(QStringLiteral("BARO_BASE_PA")));
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("BARO_BASE_PA"))->writeState(),
                              static_cast<int>(VEGAParameterController::WriteState::WriteConfirmed),
                              TestTimeout::mediumMs());
    QCOMPARE(ctrl->entryForName(QStringLiteral("BARO_BASE_PA"))->confirmedValue(), 100500);

    // Late ACK arriving AFTER timeout syncs confirmed value cleanly without crashing
    _mockLink->setParamSetFailureMode(MockLink::FailParamSetNoAck);
    paramSetFailureSpy.clear();
    ignoreLogMessage("API.QGCApplication.AppMessage", QtDebugMsg,
                     QRegularExpression(QStringLiteral("Vehicle reboot required for changes to take effect")));
    expectAppMessage(QRegularExpression(QStringLiteral("Parameter write failed")));
    QVERIFY(ctrl->applyParameterValue(QStringLiteral("BARO_BAD_MAX"), QStringLiteral("6")));
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("BARO_BAD_MAX"))->writeState(),
                              static_cast<int>(VEGAParameterController::WriteState::WriteTimedOut),
                              TestTimeout::mediumMs());
    QCOMPARE(ctrl->entryForName(QStringLiteral("BARO_BAD_MAX"))->confirmedValue(), 3);
    QTRY_VERIFY_WITH_TIMEOUT(paramSetFailureSpy.count() >= 1, TestTimeout::mediumMs());
    QCoreApplication::processEvents();
    verifyExpectedLogMessage();
    _mockLink->setParamSetFailureMode(MockLink::FailParamSetNone);
    _mockLink->emitVegaSyntheticParamValue(QStringLiteral("BARO_BAD_MAX"), 6, MAV_PARAM_TYPE_INT32);
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("BARO_BAD_MAX"))->confirmedValue(), 6,
                              TestTimeout::mediumMs());

    // --- G. Frame change + RAM-only Reboot resets edits back to firmware defaults ---
    QVERIFY(ctrl->applyParameterValue(QStringLiteral("FRAME_TYPE"), QStringLiteral("0")));
    QTRY_COMPARE_WITH_TIMEOUT(caps->frameTypeValue(), 0, TestTimeout::mediumMs());
    QCOMPARE(caps->frameTypeLabel(), QStringLiteral("Plus (0)"));
    QCOMPARE(ctrl->entryForName(QStringLiteral("FRAME_TYPE"))->confirmedValue(), 0);
    QCOMPARE(ctrl->entryForName(QStringLiteral("FRAME_TYPE"))->confirmedDisplayValue(), QStringLiteral("Plus (0)"));
    QTRY_VERIFY_WITH_TIMEOUT(!ctrl->writeInProgress(), TestTimeout::mediumMs());

    _mockLink->simulateVegaReboot();
    ctrl->refreshParameters();
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->readState(), VEGAParameterController::ReadState::Loaded, TestTimeout::mediumMs());
    ignoreLogMessage("API.QGCApplication.AppMessage", QtDebugMsg,
                     QRegularExpression(QStringLiteral("Vehicle reboot required for changes to take effect")));
    QCOMPARE(ctrl->entryForName(QStringLiteral("FRAME_TYPE"))->confirmedValue(), 1);
    QCOMPARE(ctrl->entryForName(QStringLiteral("FRAME_TYPE"))->confirmedDisplayValue(), QStringLiteral("X (1)"));
    QCOMPARE(caps->frameTypeValue(), 1);
    QCOMPARE(caps->frameTypeLabel(), QStringLiteral("X (1)"));
    QCOMPARE(ctrl->entryForName(QStringLiteral("IMU_WARMUP"))->confirmedValue(), 4);
    QCOMPARE(ctrl->entryForName(QStringLiteral("BARO_BASE_PA"))->confirmedValue(), 101325);
    QCOMPARE(ctrl->entryForName(QStringLiteral("BARO_BAD_MAX"))->confirmedValue(), 3);

    // --- H. Disconnect during pending write transitions cleanly to ConnectionLost ---
    _mockLink->setParamSetFailureMode(MockLink::FailParamSetNoAck);
    VEGAParameterEntry* const imuEntry = ctrl->entryForName(QStringLiteral("IMU_WARMUP"));
    QVERIFY(imuEntry != nullptr);
    QVERIFY(ctrl->applyParameterValue(QStringLiteral("IMU_WARMUP"), QStringLiteral("16")));
    QCOMPARE(imuEntry->writeState(), static_cast<int>(VEGAParameterController::WriteState::WritePending));
    QCOMPARE(imuEntry->confirmedValue(), 4);

    QPointer<VEGAParameterController> ctrlPtr(ctrl);
    QPointer<VEGAParameterEntry> entryPtr(imuEntry);
    bool sawConnectionLost = false;
    qint32 confirmedAtConnectionLost = -1;
    QObject::connect(imuEntry, &VEGAParameterEntry::entryChanged, this, [&]() {
        if (entryPtr &&
            (entryPtr->writeState() == static_cast<int>(VEGAParameterController::WriteState::ConnectionLost))) {
            sawConnectionLost = true;
            confirmedAtConnectionLost = entryPtr->confirmedValue();
        }
    });

    ignoreLogMessage("Utilities.StateMachine.QGCStateMachine", QtWarningMsg,
                     QRegularExpression(QStringLiteral("No active link available to send MAVLink message")));
    ignoreLogMessage("API.QGCApplication.AppMessage", QtDebugMsg,
                     QRegularExpression(QStringLiteral("Parameter (write|read) failed: param: IMU_WARMUP")));
    _disconnectMockLink();
    QVERIFY(sawConnectionLost);
    QCOMPARE(confirmedAtConnectionLost, 4);
    QTRY_VERIFY_WITH_TIMEOUT(ctrlPtr.isNull() && entryPtr.isNull(), TestTimeout::mediumMs());
}

void VEGAPluginTest::_testVegaTelemetryAndBatteryFromSysStatus()
{
    _connectMockLink(MAV_AUTOPILOT_GENERIC, MockConfiguration::FailNone, MockConfiguration::OptionVegaAries);
    QVERIFY(_vehicle);
    QVERIFY(waitForParametersReady());

    auto* const autoPilot = qobject_cast<VEGAAutoPilotPlugin*>(_vehicle->autopilotPlugin());
    QVERIFY(autoPilot != nullptr);
    VEGACapabilityModel* const caps = autoPilot->capabilities();
    VEGATelemetryModel* const telemetry = autoPilot->telemetry();
    QVERIFY(caps != nullptr);
    QVERIFY(telemetry != nullptr);
    QVERIFY(telemetry->linkActive());

    // Initial VEGA stream baseline before injecting credible battery voltage
    _mockLink->emitVegaTelemetryBurst();
    QTRY_VERIFY_WITH_TIMEOUT(telemetry->sysStatusValid() && telemetry->servoTelemetryValid() &&
                                 telemetry->rcTelemetryValid() && telemetry->imuTelemetryValid() &&
                                 telemetry->baroTelemetryValid() && telemetry->healthMetricsValid(),
                             TestTimeout::mediumMs());

    // Default VEGA UINT16_MAX battery voltage must never synthesize a valid battery reading
    QVERIFY(!telemetry->batteryVoltageValid());
    QVERIFY(!telemetry->batteryCurrentValid());
    QVERIFY(!telemetry->batteryRemainingValid());
    QCOMPARE(telemetry->powerHealthState(), VEGATelemetryModel::PowerHealthState::NotDetected);
    QCOMPARE(caps->batteryState(), VEGACapabilityModel::CapabilityState::NotDetected);
    QVERIFY(!caps->batteryVoltageKnown());
    QVERIFY(!caps->batteryCurrentKnown());
    QVERIFY(!caps->batteryPercentKnown());

    // SERVO_OUTPUT_RAW safe zeros & RC_CHANNELS unavailable sentinels
    QCOMPARE(telemetry->servoOutputs().size(), 8);
    for (const QVariant& v : telemetry->servoOutputs()) {
        QCOMPARE(v.toInt(), 0);
    }
    QCOMPARE(telemetry->rcRawCount(), 0);
    QCOMPARE(telemetry->rcRssiRaw(), 255);
    QVERIFY(!telemetry->rcRssiAvailable());
    QCOMPARE(caps->rcState(), VEGACapabilityModel::CapabilityState::Unsupported);
    QCOMPARE(caps->rcChannelCount(), 0);

    mavlink_rc_channels_t rc{};
    rc.chancount = 16;
    rc.chan1_raw = 1000;
    rc.chan2_raw = rc.chan3_raw = rc.chan4_raw = rc.chan5_raw = rc.chan6_raw = 1500;
    rc.chan7_raw = rc.chan8_raw = rc.chan9_raw = rc.chan10_raw = rc.chan11_raw = 1500;
    rc.chan12_raw = rc.chan13_raw = rc.chan14_raw = rc.chan15_raw = 1500;
    rc.chan16_raw = 2000;
    rc.chan17_raw = rc.chan18_raw = UINT16_MAX;
    rc.rssi = 255;
    mavlink_message_t sample{};
    mavlink_msg_rc_channels_encode(_vehicle->id(), MAV_COMP_ID_AUTOPILOT1, &sample, &rc);
    _vehicle->mavlinkMessageReceived(sample);
    QCOMPARE(telemetry->rcChannels().size(), 16);
    QCOMPARE(telemetry->rcChannels().first().toInt(), 1000);
    QCOMPARE(telemetry->rcChannels().last().toInt(), 2000);
    rc.chancount = 0;
    mavlink_msg_rc_channels_encode(_vehicle->id(), MAV_COMP_ID_AUTOPILOT1, &sample, &rc);
    _vehicle->mavlinkMessageReceived(sample);
    QVERIFY(telemetry->rcChannels().isEmpty());

    // Inject credible SYS_STATUS battery voltage (11.85 V) + PWR_RIP + attitude + baro + GNSS + sys_health
    _mockLink->setVegaBatteryVoltageMv(11850);
    _mockLink->setVegaPowerRippleMv(85.0f);
    _mockLink->setVegaAttitudeDeg(12.5f, -4.0f, 180.0f);
    _mockLink->setVegaBaroReadings(1008.2f, 42.5f, 1.5f);
    _mockLink->setVegaSensorHealth(true, true, true, true);
    _mockLink->setVegaSystemHealth(MAV_STATE_ACTIVE, 0, 24.5f, 48.0f, 200.0f);
    _mockLink->emitVegaTelemetryBurst();

    QTRY_VERIFY_WITH_TIMEOUT(telemetry->batteryVoltageValid() && telemetry->powerRippleValid() &&
                                 telemetry->gnssFixValid() && telemetry->sysHealthValid(),
                             TestTimeout::mediumMs());
    QVERIFY(qAbs(telemetry->batteryVoltageV() - 11.85) < 0.01);
    QVERIFY(!telemetry->batteryCurrentValid());
    QVERIFY(!telemetry->batteryRemainingValid());
    QVERIFY(qAbs(telemetry->powerRippleMv() - 85.0) < 0.1);
    QCOMPARE(telemetry->powerHealthState(), VEGATelemetryModel::PowerHealthState::Normal);
    QCOMPARE(caps->batteryState(), VEGACapabilityModel::CapabilityState::Available);
    QVERIFY(caps->batteryVoltageKnown());
    QVERIFY(qAbs(caps->batteryVoltageV() - 11.85) < 0.01);
    QVERIFY(!caps->batteryCurrentKnown());
    QVERIFY(!caps->batteryPercentKnown());

    QCOMPARE(telemetry->systemStatus(), static_cast<int>(MAV_STATE_ACTIVE));
    QCOMPARE(telemetry->sysHealthCode(), 0);
    QCOMPARE(caps->sysHealthState(), VEGACapabilityModel::CapabilityState::Available);
    QVERIFY(qAbs(telemetry->cpuPct() - 24.5) < 0.5);
    QVERIFY(qAbs(telemetry->ramPct() - 48.0) < 0.5);
    QVERIFY(qAbs(telemetry->loopHz() - 200.0) < 0.5);
    QVERIFY(telemetry->baroTelemetryValid());
    QVERIFY(qAbs(telemetry->absPressureHpa() - 1008.2) < 0.2);
    QVERIFY(qAbs(telemetry->pressureAltM() - 42.5) < 0.2);
    QCOMPARE(telemetry->gnssFixType(), 3);
    QCOMPARE(caps->gnssState(), VEGACapabilityModel::CapabilityState::Available);

    // Low voltage triggers Critical power health view without inventing current/SoC
    _mockLink->setVegaBatteryVoltageMv(9600);
    _mockLink->emitVegaTelemetryBurst();
    QTRY_COMPARE_WITH_TIMEOUT(telemetry->powerHealthState(), VEGATelemetryModel::PowerHealthState::Critical,
                              TestTimeout::mediumMs());
    QVERIFY(qAbs(telemetry->batteryVoltageV() - 9.60) < 0.01);

    // STATUSTEXT event log capture and explicit clear
    _mockLink->emitVegaStatusText(MAV_SEVERITY_INFO, QStringLiteral("VEGA telemetry health check"));
    QTRY_VERIFY_WITH_TIMEOUT(telemetry->healthLogCount() >= 1, TestTimeout::mediumMs());
    QCOMPARE(telemetry->healthLog().first().toMap().value(QStringLiteral("text")).toString(),
             QStringLiteral("VEGA telemetry health check"));
    telemetry->clearHealthLog();
    QCOMPARE(telemetry->healthLogCount(), 0);

    // Disconnect cleanup leaves no dangling telemetry pointer
    QPointer<VEGATelemetryModel> telemetryPtr(telemetry);
    _disconnectMockLink();
    QTRY_VERIFY_WITH_TIMEOUT(telemetryPtr.isNull(), TestTimeout::mediumMs());
}

void VEGAPluginTest::_testVegaSensorParamsValidationAndRejection()
{
    _connectMockLink(MAV_AUTOPILOT_GENERIC, MockConfiguration::FailNone, MockConfiguration::OptionVegaAries);
    QVERIFY(_vehicle);
    QVERIFY(waitForParametersReady());

    auto* const autoPilot = qobject_cast<VEGAAutoPilotPlugin*>(_vehicle->autopilotPlugin());
    QVERIFY(autoPilot != nullptr);
    VEGAParameterController* const ctrl = autoPilot->parameterController();
    QVERIFY(ctrl != nullptr);
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->readState(), VEGAParameterController::ReadState::Loaded, TestTimeout::mediumMs());
    ignoreLogMessage("API.QGCApplication.AppMessage", QtDebugMsg,
                     QRegularExpression(QStringLiteral("Vehicle reboot required for changes to take effect")));

    // Valid writable sensor RAM edits apply cleanly through MAVLink INT32 wire codec
    QVERIFY(ctrl->applyParameterValue(QStringLiteral("GYRO_BIAS_X_MDPS"), QStringLiteral("1250")));
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("GYRO_BIAS_X_MDPS"))->confirmedValue(), 1250,
                              TestTimeout::mediumMs());
    QTRY_VERIFY_WITH_TIMEOUT(!ctrl->writeInProgress(), TestTimeout::mediumMs());

    QVERIFY(ctrl->applyParameterValue(QStringLiteral("ACCEL_BIAS_Z_MG"), QStringLiteral("-150")));
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("ACCEL_BIAS_Z_MG"))->confirmedValue(), -150,
                              TestTimeout::mediumMs());
    QTRY_VERIFY_WITH_TIMEOUT(!ctrl->writeInProgress(), TestTimeout::mediumMs());

    QVERIFY(ctrl->applyParameterValue(QStringLiteral("BARO_BASE_PA"), QStringLiteral("100800")));
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("BARO_BASE_PA"))->confirmedValue(), 100800,
                              TestTimeout::mediumMs());
    QTRY_VERIFY_WITH_TIMEOUT(!ctrl->writeInProgress(), TestTimeout::mediumMs());

    // Cross-field validation: BARO_MIN_PA >= BARO_MAX_PA rejected locally before wire send
    QVERIFY(!ctrl->applyParameterValue(QStringLiteral("BARO_MIN_PA"), QStringLiteral("120000")));
    VEGAParameterEntry* const baroMinEntry = ctrl->entryForName(QStringLiteral("BARO_MIN_PA"));
    QVERIFY(baroMinEntry != nullptr);
    QVERIFY(!baroMinEntry->draftValid());
    QVERIFY(!baroMinEntry->statusMessage().isEmpty());
    QCOMPARE(baroMinEntry->confirmedValue(), 30000);
    ctrl->revertDraft(QStringLiteral("BARO_MIN_PA"));

    // Out-of-range IMU_WARMUP (> 64) rejected locally
    QVERIFY(!ctrl->applyParameterValue(QStringLiteral("IMU_WARMUP"), QStringLiteral("100")));
    VEGAParameterEntry* const warmupEntry = ctrl->entryForName(QStringLiteral("IMU_WARMUP"));
    QVERIFY(warmupEntry != nullptr);
    QVERIFY(!warmupEntry->draftValid());
    QVERIFY(!warmupEntry->statusMessage().isEmpty());
    QCOMPARE(warmupEntry->confirmedValue(), 4);
    ctrl->revertDraft(QStringLiteral("IMU_WARMUP"));

    // Read-only hardware/schema params always reject writes
    QVERIFY(!ctrl->applyParameterValue(QStringLiteral("CAL_SCHEMA"), QStringLiteral("2")));
    QVERIFY(!ctrl->applyParameterValue(QStringLiteral("MAG_SUPPORTED"), QStringLiteral("1")));
    QVERIFY(!ctrl->applyParameterValue(QStringLiteral("RC_ENABLE"), QStringLiteral("0")));
    QVERIFY(!ctrl->applyParameterValue(QStringLiteral("PWM_OPERATIONAL"), QStringLiteral("0")));
    QVERIFY(!ctrl->applyParameterValue(QStringLiteral("PID_SUPPORTED"), QStringLiteral("0")));
    QCOMPARE(ctrl->entryForName(QStringLiteral("PID_ROLL_KP_MP"))->confirmedValue(), 10);
    QCOMPARE(ctrl->entryForName(QStringLiteral("MOTOR_ENABLE"))->confirmedValue(), 0);
    QCOMPARE(ctrl->entryForName(QStringLiteral("PWM_OPERATIONAL"))->confirmedValue(), 1);
    QCOMPARE(ctrl->entryForName(QStringLiteral("PID_SUPPORTED"))->confirmedValue(), 1);

    // Phase 4 unlocked RW tuning & motor enable parameters accept valid writes
    QVERIFY(ctrl->applyParameterValue(QStringLiteral("PID_ROLL_KP_MP"), QStringLiteral("100")));
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("PID_ROLL_KP_MP"))->confirmedValue(), 100,
                              TestTimeout::mediumMs());
    QTRY_VERIFY_WITH_TIMEOUT(!ctrl->writeInProgress(), TestTimeout::mediumMs());

    QVERIFY(ctrl->applyParameterValue(QStringLiteral("MOTOR_ENABLE"), QStringLiteral("1")));
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("MOTOR_ENABLE"))->confirmedValue(), 1,
                              TestTimeout::mediumMs());
    QTRY_VERIFY_WITH_TIMEOUT(!ctrl->writeInProgress(), TestTimeout::mediumMs());

    // MIX_IDLE_US is writable within its valid range
    QVERIFY(ctrl->applyParameterValue(QStringLiteral("MIX_IDLE_US"), QStringLiteral("1100")));
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("MIX_IDLE_US"))->confirmedValue(), 1100,
                              TestTimeout::mediumMs());
    QTRY_VERIFY_WITH_TIMEOUT(!ctrl->writeInProgress(), TestTimeout::mediumMs());

    // Simulate firmware reboot -> all sensor RAM edits reset back to defaults
    _mockLink->simulateVegaReboot();
    ctrl->refreshParameters();
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->readState(), VEGAParameterController::ReadState::Loaded, TestTimeout::mediumMs());
    ignoreLogMessage("API.QGCApplication.AppMessage", QtDebugMsg,
                     QRegularExpression(QStringLiteral("Vehicle reboot required for changes to take effect")));
    QCOMPARE(ctrl->entryForName(QStringLiteral("GYRO_BIAS_X_MDPS"))->confirmedValue(), 0);
    QCOMPARE(ctrl->entryForName(QStringLiteral("ACCEL_BIAS_Z_MG"))->confirmedValue(), 0);
    QCOMPARE(ctrl->entryForName(QStringLiteral("BARO_BASE_PA"))->confirmedValue(), 101325);
}

void VEGAPluginTest::_testVegaUnsupportedCommandsAndFaultStates()
{
    _connectMockLink(MAV_AUTOPILOT_GENERIC, MockConfiguration::FailNone, MockConfiguration::OptionVegaAries);
    QVERIFY(_vehicle);
    QVERIFY(waitForParametersReady());

    auto* const autoPilot = qobject_cast<VEGAAutoPilotPlugin*>(_vehicle->autopilotPlugin());
    QVERIFY(autoPilot != nullptr);
    VEGACapabilityModel* const caps = autoPilot->capabilities();
    VEGATelemetryModel* const telemetry = autoPilot->telemetry();
    QVERIFY(caps != nullptr);
    QVERIFY(telemetry != nullptr);

    // Defensive null-vehicle guards on models
    {
        expectLogMessage("AutoPilotPlugins.VEGA.VEGACapabilityModel", QtWarningMsg,
                         QRegularExpression(QStringLiteral("Constructed with null Vehicle")));
        VEGACapabilityModel nullCaps(nullptr);
        verifyExpectedLogMessage();

        expectLogMessage("AutoPilotPlugins.VEGA.VEGATelemetryModel", QtWarningMsg,
                         QRegularExpression(QStringLiteral("Constructed with null Vehicle")));
        VEGATelemetryModel nullTelemetry(nullptr);
        verifyExpectedLogMessage();

        QCOMPARE(nullCaps.connectionState(), VEGACapabilityModel::CapabilityState::Unknown);
        QVERIFY(!nullTelemetry.linkActive());
        QVERIFY(!nullTelemetry.batteryVoltageValid());
    }

    // Verify VEGA command rejection behavior via Vehicle::mavCommandResult
    QSignalSpy cmdResultSpy(_vehicle, &Vehicle::mavCommandResult);
    QVERIFY(cmdResultSpy.isValid());

    auto verifyCommandResult = [&](MAV_CMD cmd, MAV_RESULT expectedResult, float param1 = 0.0f, float param2 = 0.0f,
                                   float param3 = 0.0f, float param4 = 0.0f) {
        cmdResultSpy.clear();
        _vehicle->sendMavCommand(_vehicle->defaultComponentId(), cmd, false, param1, param2, param3, param4);
        QTRY_VERIFY_WITH_TIMEOUT(cmdResultSpy.count() >= 1, TestTimeout::mediumMs());
        const QList<QVariant> args = cmdResultSpy.last();
        QCOMPARE(args.at(2).toInt(), static_cast<int>(cmd));
        QCOMPARE(args.at(3).toInt(), static_cast<int>(expectedResult));
    };

    verifyCommandResult(MAV_CMD_COMPONENT_ARM_DISARM, MAV_RESULT_DENIED, 1.0f);
    verifyCommandResult(MAV_CMD_PREFLIGHT_CALIBRATION, MAV_RESULT_UNSUPPORTED, 0.0f, 1.0f);
    // Motor test denied while MOTOR_ENABLE = 0
    verifyCommandResult(MAV_CMD_DO_MOTOR_TEST, MAV_RESULT_DENIED, 1.0f, 0.0f, 10.0f, 1.0f);
    verifyCommandResult(MAV_CMD_DO_SET_MODE, MAV_RESULT_UNSUPPORTED, 0.0f, 2.0f);

    // Enabling MOTOR_ENABLE allows motor test (<= MOT_TEST_MAX_PCT) while still blocking un-unlocked Arm
    _mockLink->setInt32ParamValue(MAV_COMP_ID_AUTOPILOT1, QStringLiteral("MOTOR_ENABLE"), 1);
    _mockLink->emitVegaTelemetryBurst();
    verifyCommandResult(MAV_CMD_COMPONENT_ARM_DISARM, MAV_RESULT_DENIED, 1.0f);
    verifyCommandResult(MAV_CMD_COMPONENT_ARM_DISARM, MAV_RESULT_ACCEPTED, 0.0f);
    verifyCommandResult(MAV_CMD_DO_MOTOR_TEST, MAV_RESULT_ACCEPTED, 1.0f, 0.0f, 10.0f, 1.0f);
    verifyCommandResult(MAV_CMD_DO_MOTOR_TEST, MAV_RESULT_DENIED, 1.0f, 0.0f, 30.0f, 1.0f);

    // Inject sensor faults, critical sys_health, and invalid battery voltage
    _mockLink->setVegaSensorHealth(false, false, false, false);
    _mockLink->setVegaBatteryVoltageMv(UINT16_MAX);
    _mockLink->setVegaSystemHealth(MAV_STATE_CRITICAL, 2, 92.0f, 88.0f, 150.0f);
    _mockLink->emitVegaTelemetryBurst();

    QTRY_VERIFY_WITH_TIMEOUT((caps->imuState() == VEGACapabilityModel::CapabilityState::NotDetected) &&
                                 (caps->baroState() == VEGACapabilityModel::CapabilityState::NotDetected) &&
                                 (caps->gnssState() == VEGACapabilityModel::CapabilityState::NotDetected) &&
                                 (caps->batteryState() == VEGACapabilityModel::CapabilityState::NotDetected) &&
                                 (caps->sysHealthState() == VEGACapabilityModel::CapabilityState::NotDetected),
                             TestTimeout::mediumMs());

    QCOMPARE(telemetry->systemStatus(), static_cast<int>(MAV_STATE_CRITICAL));
    QCOMPARE(telemetry->sysHealthCode(), 2);
    QVERIFY(!telemetry->batteryVoltageValid());
    QCOMPARE(caps->armingState(), VEGACapabilityModel::CapabilityState::Supported);
    QCOMPARE(caps->motorOutputState(), VEGACapabilityModel::CapabilityState::Available);
    QCOMPARE(caps->magState(), VEGACapabilityModel::CapabilityState::Unsupported);
}

void VEGAPluginTest::_testVegaFlightModesReadinessAndCapabilities()
{
    _connectMockLink(MAV_AUTOPILOT_GENERIC, MockConfiguration::FailNone, MockConfiguration::OptionVegaAries);
    QVERIFY(_vehicle);
    QVERIFY(waitForParametersReady());

    auto* const vegaPlugin = qobject_cast<VEGAFirmwarePlugin*>(_vehicle->firmwarePlugin());
    auto* const autoPilot = qobject_cast<VEGAAutoPilotPlugin*>(_vehicle->autopilotPlugin());
    QVERIFY(vegaPlugin != nullptr);
    QVERIFY(autoPilot != nullptr);
    VEGATelemetryModel* const telemetry = autoPilot->telemetry();
    QVERIFY(telemetry != nullptr);

    // Flight mode selection and DO_SET_MODE 176 support
    const QStringList names = {QStringLiteral("Stabilize"), QStringLiteral("Alt Hold"), QStringLiteral("Loiter"),
                               QStringLiteral("RTL"),       QStringLiteral("Land"),     QStringLiteral("Takeoff"),
                               QStringLiteral("Manual"),    QStringLiteral("Guided"),   QStringLiteral("Auto")};
    QCOMPARE(vegaPlugin->flightModes(_vehicle), names);
    QCOMPARE(vegaPlugin->flightMode(0, 0), QStringLiteral("PreFlight"));
    for (qsizetype i = 0; i < names.size(); ++i) {
        QCOMPARE(vegaPlugin->flightMode(MAV_MODE_FLAG_CUSTOM_MODE_ENABLED, static_cast<uint32_t>(i)), names.at(i));
        uint8_t baseMode = 0;
        uint32_t customMode = 99;
        QVERIFY(vegaPlugin->setFlightMode(names.at(i), &baseMode, &customMode));
        QCOMPARE(baseMode, static_cast<uint8_t>(MAV_MODE_FLAG_CUSTOM_MODE_ENABLED));
        QCOMPARE(customMode, static_cast<uint32_t>(i));
    }
    QVERIFY(vegaPlugin->MAV_CMD_DO_SET_MODE_is_supported());
    QVERIFY(_vehicle->flightModeSetAvailable());

    // Capability and readiness gating for VEGA Phase 4
    QVERIFY(vegaPlugin->supportsArming(_vehicle));
    QVERIFY(vegaPlugin->supportsSetHome(_vehicle));
    QVERIFY(vegaPlugin->supportsMissionUpload(_vehicle));
    QVERIFY(vegaPlugin->supportedMissionCommands(_vehicle->vehicleClass()).contains(MAV_CMD_DO_SET_HOME));
    QVERIFY(_vehicle->supports()->arming());
    QVERIFY(_vehicle->supports()->setHome());
    QVERIFY(_vehicle->supports()->missionUpload());
    QVERIFY(_vehicle->readiness() != nullptr);
    QVERIFY(!_vehicle->readiness()->canArm());
    QVERIFY(!_vehicle->readiness()->canTakeoff());
    QVERIFY(!_vehicle->readiness()->canStartMission());

    QVERIFY(!telemetry->armed());
    QTRY_COMPARE_WITH_TIMEOUT(_vehicle->flightMode(), QStringLiteral("Stabilize"), TestTimeout::mediumMs());
    QCOMPARE(telemetry->flightModeLabel(), _vehicle->flightMode());
    QVERIFY(!telemetry->airspeedValid());
    QCOMPARE(telemetry->airspeedMs(), 0.0);
    QVERIFY(telemetry->missionUploadSupported());
    QVERIFY(!telemetry->tlogStatusLabel().isEmpty());
}

void VEGAPluginTest::_testVegaDashboardTelemetryStalenessAndGnss()
{
    _connectMockLink(MAV_AUTOPILOT_GENERIC, MockConfiguration::FailNone, MockConfiguration::OptionVegaAries);
    QVERIFY(_vehicle);
    QVERIFY(waitForParametersReady());

    auto* const autoPilot = qobject_cast<VEGAAutoPilotPlugin*>(_vehicle->autopilotPlugin());
    QVERIFY(autoPilot != nullptr);
    VEGATelemetryModel* const telemetry = autoPilot->telemetry();
    QVERIFY(telemetry != nullptr);

    // Inject full 3D GNSS fix, speed, MSL altitude, baro AGL, and fresh periodic telemetry
    _mockLink->setVegaGnssFix(GPS_FIX_TYPE_3D_FIX, 11, 37.4220, -122.0841, 45.2, 4.75);
    _mockLink->setVegaBaroReadings(1009.5f, 38.0f, 3.5f);
    _mockLink->emitVegaTelemetryBurst();

    QTRY_VERIFY_WITH_TIMEOUT(telemetry->gnssFixValid() && telemetry->absAltValid() && telemetry->groundSpeedValid() &&
                                 telemetry->relativeAltValid() && !telemetry->telemetryStale(),
                             TestTimeout::mediumMs());
    QCOMPARE(telemetry->gnssFixType(), static_cast<int>(GPS_FIX_TYPE_3D_FIX));
    QCOMPARE(telemetry->gnssSatellites(), 11);
    QVERIFY(qAbs(telemetry->absAltM() - 45.2) < 0.25);
    QVERIFY(qAbs(telemetry->groundSpeedMs() - 4.75) < 0.15);
    QVERIFY(qAbs(telemetry->relativeAltM() - 3.5) < 0.15);
    QVERIFY(!telemetry->airspeedValid());

    // Suspend periodic telemetry stream -> stale watchdog detects timeout while link stays up
    _mockLink->setVegaTelemetrySuspended(true);
    telemetry->setStaleTimeoutMs(120);
    QTRY_VERIFY_WITH_TIMEOUT(telemetry->telemetryStale(), TestTimeout::mediumMs());
    QVERIFY(telemetry->linkActive());

    // Resume periodic stream -> staleness clears immediately upon fresh packet arrival
    _mockLink->setVegaTelemetrySuspended(false);
    _mockLink->emitVegaTelemetryBurst();
    QTRY_VERIFY_WITH_TIMEOUT(!telemetry->telemetryStale(), TestTimeout::mediumMs());
}

void VEGAPluginTest::_testVegaReliabilityAndMissionProtocol()
{
    _connectMockLink(MAV_AUTOPILOT_GENERIC, MockConfiguration::FailNone, MockConfiguration::OptionVegaAries);
    QVERIFY(_vehicle);
    QVERIFY(waitForParametersReady());

    auto* const autoPilot = qobject_cast<VEGAAutoPilotPlugin*>(_vehicle->autopilotPlugin());
    QVERIFY(autoPilot != nullptr);
    VEGATelemetryModel* const telemetry = autoPilot->telemetry();
    QVERIFY(telemetry != nullptr);

    // A fully unacknowledged command is expected to exhaust the command queue retries below.
    ignoreLogMessage("Vehicle.MavCommandQueue", QtWarningMsg,
                     QRegularExpression(QStringLiteral("Giving up sending command after max retries")));

    // 1. Command query ACK + explicit rejection/denial recorded in commandHistory
    telemetry->clearCommandHistory();
    telemetry->requestAutopilotCapabilities();
    QTRY_VERIFY_WITH_TIMEOUT(telemetry->commandHistoryCount() >= 1, TestTimeout::mediumMs());
    QCOMPARE(telemetry->commandHistory().first().toMap().value(QStringLiteral("resultLabel")).toString(),
             QStringLiteral("MAV_RESULT_ACCEPTED"));

    telemetry->probeCommand(MAV_CMD_COMPONENT_ARM_DISARM, 1.0f);
    QTRY_VERIFY_WITH_TIMEOUT(telemetry->commandHistoryCount() >= 2, TestTimeout::mediumMs());
    QCOMPARE(telemetry->commandHistory().first().toMap().value(QStringLiteral("resultLabel")).toString(),
             QStringLiteral("Blocked"));

    telemetry->probeCommand(MAV_CMD_DO_SET_MODE, 1.0f);
    QTRY_VERIFY_WITH_TIMEOUT(telemetry->commandHistoryCount() >= 3, TestTimeout::mediumMs());
    QCOMPARE(telemetry->commandHistory().first().toMap().value(QStringLiteral("resultLabel")).toString(),
             QStringLiteral("Blocked"));

    // 2. Dropped ACK once for retryable MAV_CMD_REQUEST_MESSAGE recovers automatically on retry
    _mockLink->setVegaDropNextCommandAck(MAV_CMD_REQUEST_MESSAGE, true);
    const int beforeRetryCount = telemetry->commandHistoryCount();
    telemetry->requestTelemetrySnapshot(MAVLINK_MSG_ID_SYS_STATUS);
    QTRY_VERIFY_WITH_TIMEOUT(telemetry->commandHistoryCount() > beforeRetryCount, TestTimeout::mediumMs());
    QCOMPARE(telemetry->commandHistory().first().toMap().value(QStringLiteral("resultLabel")).toString(),
             QStringLiteral("MAV_RESULT_ACCEPTED"));

    // 3. Complete command timeout records Timeout cleanly without hanging
    _mockLink->setRequestMessageNoResponse(MAVLINK_MSG_ID_SYS_STATUS, true);
    const int beforeTimeoutCount = telemetry->commandHistoryCount();
    telemetry->requestTelemetrySnapshot(MAVLINK_MSG_ID_SYS_STATUS);
    QTRY_VERIFY_WITH_TIMEOUT(telemetry->commandHistoryCount() > beforeTimeoutCount, TestTimeout::longMs());
    QCOMPARE(telemetry->commandHistory().first().toMap().value(QStringLiteral("resultLabel")).toString(),
             QStringLiteral("Timeout"));
    _mockLink->setRequestMessageNoResponse(MAVLINK_MSG_ID_SYS_STATUS, false);

    // 4. Duplicate/unexpected COMMAND_ACK does not corrupt state or crash
    _mockLink->emitVegaDuplicateCommandAck(MAV_CMD_REQUEST_AUTOPILOT_CAPABILITIES, MAV_RESULT_ACCEPTED);
    QCoreApplication::processEvents();

    // 5. Mission protocol: download and upload handshakes work, interrupted download recovers cleanly
    telemetry->refreshMissionFromVehicle();
    QTRY_COMPARE_WITH_TIMEOUT(telemetry->missionItemCount(), 0, TestTimeout::mediumMs());
    QTRY_VERIFY_WITH_TIMEOUT(telemetry->missionSyncStatus().contains(QStringLiteral("Synced")),
                             TestTimeout::mediumMs());

    // A failed read ends with the same items-available signal as a successful empty list.
    const QString timeoutMessage = QStringLiteral("Mission request list failed, maximum retries exceeded.");
    QVERIFY(QMetaObject::invokeMethod(telemetry, "_onMissionInProgressChanged", Q_ARG(bool, true)));
    const int timeoutCode = PlanManager::MaxRetryExceeded;
    QVERIFY(QMetaObject::invokeMethod(telemetry, "_onMissionError", Q_ARG(int, timeoutCode),
                                      Q_ARG(QString, timeoutMessage)));
    QVERIFY(QMetaObject::invokeMethod(telemetry, "_onMissionInProgressChanged", Q_ARG(bool, false)));
    QVERIFY(QMetaObject::invokeMethod(telemetry, "_onMissionItemsAvailable", Q_ARG(bool, false)));
    QCOMPARE(telemetry->missionLastError(), timeoutMessage);
    QCOMPARE(telemetry->missionSyncStatus(), QStringLiteral("Transfer Error"));

    // Interrupted first MISSION_REQUEST_LIST recovers cleanly via PlanManager retry
    _mockLink->setVegaMissionDropNextRequestList(true);
    telemetry->refreshMissionFromVehicle();
    QVERIFY(telemetry->missionLastError().isEmpty());
    QTRY_VERIFY_WITH_TIMEOUT(telemetry->missionSyncStatus().contains(QStringLiteral("Synced")),
                             TestTimeout::mediumMs());

    // Unexpected MISSION_ACK while idle is ignored safely without crash
    _mockLink->emitVegaUnexpectedMissionAck(MAV_MISSION_ERROR);
    QCoreApplication::processEvents();

    // Mission upload completes through MockLink's MISSION_COUNT/ITEM handshake.
    PlanMasterController planCtrl;
    planCtrl.setFlyView(false);
    planCtrl.start();
    QVERIFY(planCtrl.missionUploadSupported());
    _mockLink->clearReceivedMavlinkMessageCounts();
    planCtrl.sendToVehicle();
    QTRY_VERIFY_WITH_TIMEOUT(_mockLink->receivedMavlinkMessageCount(MAVLINK_MSG_ID_MISSION_COUNT) >= 1,
                             TestTimeout::mediumMs());
    QTRY_VERIFY_WITH_TIMEOUT(!_vehicle->missionManager()->inProgress(), TestTimeout::mediumMs());

    // 6. Connection loss during pending command tears down cleanly
    _mockLink->setRequestMessageNoResponse(MAVLINK_MSG_ID_HIGHRES_IMU, true);
    telemetry->requestTelemetrySnapshot(MAVLINK_MSG_ID_HIGHRES_IMU);
    QPointer<VEGATelemetryModel> telemetryPtr(telemetry);
    _disconnectMockLink();
    QTRY_VERIFY_WITH_TIMEOUT(telemetryPtr.isNull(), TestTimeout::mediumMs());
}

void VEGAPluginTest::_testVegaSessionAnalytics()
{
    _connectMockLink(MAV_AUTOPILOT_GENERIC, MockConfiguration::FailNone, MockConfiguration::OptionVegaAries);
    QVERIFY(_vehicle);
    QVERIFY(waitForParametersReady());

    auto* const autoPilot = qobject_cast<VEGAAutoPilotPlugin*>(_vehicle->autopilotPlugin());
    QVERIFY(autoPilot != nullptr);
    VEGATelemetryModel* const telemetry = autoPilot->telemetry();
    VEGASessionAnalytics* const analytics = autoPilot->analytics();
    QVERIFY(telemetry != nullptr);
    QVERIFY(analytics != nullptr);

    _mockLink->setVegaBatteryVoltageMv(11850);
    _mockLink->setVegaGnssFix(GPS_FIX_TYPE_3D_FIX, 9, 37.4220, -122.0841, 45.2, 4.0);
    _mockLink->setVegaBaroReadings(1009.0f, 41.0f, 3.0f);
    _mockLink->emitVegaTelemetryBurst();
    QTRY_VERIFY_WITH_TIMEOUT(telemetry->gnssFixValid() && telemetry->absAltValid() && telemetry->groundSpeedValid() &&
                                 telemetry->relativeAltValid(),
                             TestTimeout::mediumMs());

    analytics->resetSession();
    QTRY_VERIFY_WITH_TIMEOUT(analytics->sessionActive(), TestTimeout::shortMs());
    analytics->sampleNow();
    analytics->sampleNow();

    QVERIFY(analytics->sessionActive());
    QVERIFY(analytics->sampleCount() >= 2);
    QCOMPARE(analytics->sampleCount(), analytics->freshSampleCount());
    QVERIFY(analytics->groundSpeedMeasured());
    QVERIFY(analytics->groundSpeedSampleCount() >= 2);
    QVERIFY(qAbs(analytics->groundSpeedMaxMs() - 4.0) < 0.05);
    QVERIFY(qAbs(analytics->groundSpeedAvgMs() - 4.0) < 0.05);

    // Altitude prefers GNSS MSL while a fix exists and never mixes sources in one range
    QVERIFY(analytics->altitudeMeasured());
    QVERIFY(analytics->altitudeSampleCount() >= 2);
    QVERIFY(analytics->altitudeSourceLabel().contains(QStringLiteral("MSL")));
    QVERIFY(qAbs(analytics->altitudeMaxM() - 45.2) < 0.3);
    QVERIFY(analytics->altitudeDeltaM() < 0.01);
    QCOMPARE(analytics->availabilityPct(), 100.0);
    QVERIFY(analytics->summaryText().contains(QStringLiteral("calculated")));
    QVERIFY(analytics->summaryText().contains(QStringLiteral("ground speed")));
    QVERIFY(analytics->summaryText().contains(QStringLiteral("Airspeed is unavailable")));

    // A second, faster sample updates both the maximum and the calculated average
    _mockLink->setVegaGnssFix(GPS_FIX_TYPE_3D_FIX, 9, 37.4221, -122.0842, 46.0, 8.0);
    _mockLink->emitVegaTelemetryBurst();
    QTRY_VERIFY_WITH_TIMEOUT(qAbs(telemetry->groundSpeedMs() - 8.0) < 0.1, TestTimeout::mediumMs());
    analytics->sampleNow();
    QVERIFY(analytics->groundSpeedSampleCount() >= 3);
    QVERIFY(qAbs(analytics->groundSpeedMaxMs() - 8.0) < 0.1);
    QVERIFY(analytics->groundSpeedAvgMs() > 4.0);

    // Stale telemetry contributes no measurement but is counted as an availability gap
    _mockLink->setVegaTelemetrySuspended(true);
    telemetry->setStaleTimeoutMs(120);
    QTRY_VERIFY_WITH_TIMEOUT(telemetry->telemetryStale(), TestTimeout::mediumMs());
    const int freshBeforeStale = analytics->freshSampleCount();
    analytics->sampleNow();
    QCOMPARE(analytics->stalePeriodCount(), 1);
    QCOMPARE(analytics->freshSampleCount(), freshBeforeStale);
    QVERIFY(analytics->groundSpeedSampleCount() >= 3);
    QTRY_VERIFY_WITH_TIMEOUT((analytics->sampleNow(), analytics->availabilityPct() < 100.0), TestTimeout::mediumMs());

    // Recovery closes the stale period without double counting it
    _mockLink->setVegaTelemetrySuspended(false);
    _mockLink->emitVegaTelemetryBurst();
    QTRY_VERIFY_WITH_TIMEOUT(!telemetry->telemetryStale(), TestTimeout::mediumMs());
    analytics->sampleNow();
    QCOMPARE(analytics->stalePeriodCount(), 1);
    QVERIFY(analytics->freshSampleCount() > freshBeforeStale);
    QVERIFY(analytics->totalStaleMs() > 0);

    // Losing the fix switches the altitude source to barometric AGL and restarts the range
    _mockLink->setVegaGnssFix(GPS_FIX_TYPE_NO_FIX, 0, 0.0, 0.0, 0.0, 0.0);
    _mockLink->setVegaBaroReadings(1009.0f, 41.0f, 7.5f);
    _mockLink->emitVegaTelemetryBurst();
    QTRY_VERIFY_WITH_TIMEOUT(!telemetry->absAltValid() && !telemetry->groundSpeedValid(), TestTimeout::mediumMs());
    analytics->sampleNow();
    QVERIFY(analytics->altitudeSourceLabel().contains(QStringLiteral("Barometric")));
    QVERIFY(analytics->altitudeSampleCount() >= 1);
    QVERIFY(qAbs(analytics->altitudeMinM() - 7.5) < 0.2);
    QVERIFY(analytics->groundSpeedSampleCount() >= 3);

    // Reset clears every accumulator while the session keeps sampling the live link
    analytics->resetSession();
    QCOMPARE(analytics->sampleCount(), 0);
    QCOMPARE(analytics->groundSpeedSampleCount(), 0);
    QCOMPARE(analytics->altitudeSampleCount(), 0);
    QCOMPARE(analytics->stalePeriodCount(), 0);
    QVERIFY(!analytics->groundSpeedMeasured());
}

void VEGAPluginTest::_testVegaDiagnosticsAndEventTimeline()
{
    _connectMockLink(MAV_AUTOPILOT_GENERIC, MockConfiguration::FailNone, MockConfiguration::OptionVegaAries);
    QVERIFY(_vehicle);
    QVERIFY(waitForParametersReady());

    auto* const autoPilot = qobject_cast<VEGAAutoPilotPlugin*>(_vehicle->autopilotPlugin());
    QVERIFY(autoPilot != nullptr);
    VEGATelemetryModel* const telemetry = autoPilot->telemetry();
    VEGADiagnosticsModel* const diagnostics = autoPilot->diagnostics();
    QVERIFY(telemetry != nullptr);
    QVERIFY(diagnostics != nullptr);

    QTRY_COMPARE_WITH_TIMEOUT(diagnostics->diagnosticCount(), 9, TestTimeout::mediumMs());

    auto diagnosticById = [&](const QString& id) {
        for (const QVariant& value : diagnostics->diagnostics()) {
            const QVariantMap entry = value.toMap();
            if (entry.value(QStringLiteral("id")).toString() == id) {
                return entry;
            }
        }
        return QVariantMap();
    };

    // Every diagnostic carries identifier, category, severity, description, timestamp, status and evidence class
    for (const QVariant& value : diagnostics->diagnostics()) {
        const QVariantMap entry = value.toMap();
        QVERIFY(!entry.value(QStringLiteral("id")).toString().isEmpty());
        QVERIFY(!entry.value(QStringLiteral("category")).toString().isEmpty());
        QVERIFY(!entry.value(QStringLiteral("description")).toString().isEmpty());
        QVERIFY(!entry.value(QStringLiteral("timestamp")).toString().isEmpty());
        QVERIFY(!entry.value(QStringLiteral("status")).toString().isEmpty());
        QVERIFY(!entry.value(QStringLiteral("classification")).toString().isEmpty());
        QVERIFY(!entry.value(QStringLiteral("severityLabel")).toString().isEmpty());
    }
    QCOMPARE(VEGADiagnosticsModel::severityLabel(VEGADiagnosticsModel::Severity::Error), QStringLiteral("ERROR"));
    QCOMPARE(VEGADiagnosticsModel::severityLabel(VEGADiagnosticsModel::Severity::Warning), QStringLiteral("WARNING"));
    QCOMPARE(VEGADiagnosticsModel::severityLabel(VEGADiagnosticsModel::Severity::Info), QStringLiteral("INFO"));

    // 1. Healthy 3D fix lowers the GNSS diagnostic and records a fix-acquired event
    _mockLink->setVegaGnssFix(GPS_FIX_TYPE_3D_FIX, 10, 37.4220, -122.0841, 45.2, 2.0);
    _mockLink->setVegaBatteryVoltageMv(11850);
    _mockLink->emitVegaTelemetryBurst();
    QTRY_VERIFY_WITH_TIMEOUT(telemetry->gnssFixValid() && telemetry->batteryVoltageValid(), TestTimeout::mediumMs());
    QTRY_VERIFY_WITH_TIMEOUT(
        diagnosticById(QStringLiteral("VEGA-GNSS-001")).value(QStringLiteral("severity")).toInt() ==
            static_cast<int>(VEGADiagnosticsModel::Severity::Info),
        TestTimeout::mediumMs());

    bool fixAcquiredEvent = false;
    for (const QVariant& value : diagnostics->events()) {
        if (value.toMap().value(QStringLiteral("description")).toString().contains(QStringLiteral("fix acquired"))) {
            fixAcquiredEvent = true;
            break;
        }
    }
    QVERIFY(fixAcquiredEvent);

    // 2. Losing the fix is a WARNING with an explicit fix-lost transition event, not a hardware fault
    _mockLink->setVegaGnssFix(GPS_FIX_TYPE_NO_FIX, 0, 0.0, 0.0, 0.0, 0.0);
    _mockLink->emitVegaTelemetryBurst();
    QTRY_VERIFY_WITH_TIMEOUT(!telemetry->gnssFixValid(), TestTimeout::mediumMs());
    QTRY_COMPARE_WITH_TIMEOUT(diagnosticById(QStringLiteral("VEGA-GNSS-001")).value(QStringLiteral("severity")).toInt(),
                              static_cast<int>(VEGADiagnosticsModel::Severity::Warning), TestTimeout::mediumMs());
    QCOMPARE(diagnosticById(QStringLiteral("VEGA-GNSS-001")).value(QStringLiteral("classification")).toString(),
             QStringLiteral("Inspection required"));
    QTRY_VERIFY_WITH_TIMEOUT(diagnostics->events().last().toMap().value(QStringLiteral("severity")).toInt() >=
                                 static_cast<int>(VEGADiagnosticsModel::Severity::Warning),
                             TestTimeout::mediumMs());

    // 3. Critically low battery becomes an ERROR diagnostic
    _mockLink->setVegaBatteryVoltageMv(9600);
    _mockLink->emitVegaTelemetryBurst();
    QTRY_COMPARE_WITH_TIMEOUT(telemetry->powerHealthState(), VEGATelemetryModel::PowerHealthState::Critical,
                              TestTimeout::mediumMs());
    QTRY_COMPARE_WITH_TIMEOUT(diagnosticById(QStringLiteral("VEGA-PWR-001")).value(QStringLiteral("severity")).toInt(),
                              static_cast<int>(VEGADiagnosticsModel::Severity::Error), TestTimeout::mediumMs());
    QCOMPARE(diagnosticById(QStringLiteral("VEGA-PWR-001")).value(QStringLiteral("severityLabel")).toString(),
             QStringLiteral("ERROR"));
    QVERIFY(diagnostics->overallSeverity() >= static_cast<int>(VEGADiagnosticsModel::Severity::Error));

    // 4. Firmware STATUSTEXT is surfaced as a firmware-reported WARNING
    _mockLink->emitVegaStatusText(MAV_SEVERITY_WARNING, QStringLiteral("Phase 5 diagnostic warning"));
    QTRY_VERIFY_WITH_TIMEOUT(telemetry->healthLogCount() >= 1, TestTimeout::mediumMs());
    QTRY_COMPARE_WITH_TIMEOUT(diagnosticById(QStringLiteral("VEGA-FW-002")).value(QStringLiteral("severity")).toInt(),
                              static_cast<int>(VEGADiagnosticsModel::Severity::Warning), TestTimeout::mediumMs());
    QVERIFY(diagnosticById(QStringLiteral("VEGA-FW-002"))
                .value(QStringLiteral("description"))
                .toString()
                .contains(QStringLiteral("Phase 5 diagnostic warning")));

    // 5. Repeated identical bursts must not replay an already-recorded state transition
    const int eventsBeforeRepeat = diagnostics->eventCount();
    for (int i = 0; i < 3; ++i) {
        _mockLink->emitVegaTelemetryBurst();
        QCoreApplication::processEvents();
    }
    telemetry->evaluateStaleness();
    QCoreApplication::processEvents();
    QCOMPARE(diagnostics->eventCount(), eventsBeforeRepeat);

    // 6. Timeline is chronological and bounded
    qint64 previousEpochMs = 0;
    for (const QVariant& value : diagnostics->events()) {
        const qint64 epochMs = value.toMap().value(QStringLiteral("epochMs")).toLongLong();
        QVERIFY(epochMs >= previousEpochMs);
        previousEpochMs = epochMs;
    }
    QVERIFY(diagnostics->eventCount() <= VEGADiagnosticsModel::MAX_EVENT_ENTRIES);

    diagnostics->clearEvents();
    QCOMPARE(diagnostics->eventCount(), 0);
}

void VEGAPluginTest::_testVegaTelemetryLogAnalysis()
{
    _connectMockLink(MAV_AUTOPILOT_GENERIC, MockConfiguration::FailNone, MockConfiguration::OptionVegaAries);
    QVERIFY(_vehicle);
    QVERIFY(waitForParametersReady());

    auto* const autoPilot = qobject_cast<VEGAAutoPilotPlugin*>(_vehicle->autopilotPlugin());
    QVERIFY(autoPilot != nullptr);
    VEGATelemetryLogAnalyzer* const analyzer = autoPilot->logAnalyzer();
    QVERIFY(analyzer != nullptr);

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString logPath = tempDir.filePath(QStringLiteral("vega_session.tlog"));

    constexpr quint64 baseUs = 1700000000000000ULL;
    QFile logFile(logPath);
    QVERIFY(logFile.open(QIODevice::WriteOnly));

    mavlink_message_t message{};
    mavlink_heartbeat_t heartbeat{};
    heartbeat.type = MAV_TYPE_QUADROTOR;
    heartbeat.autopilot = MAV_AUTOPILOT_GENERIC;
    heartbeat.system_status = MAV_STATE_STANDBY;
    heartbeat.mavlink_version = 3;
    mavlink_msg_heartbeat_encode(1, 1, &message, &heartbeat);
    QVERIFY(vegaPhase5AppendTlogRecord(logFile, baseUs, message));

    mavlink_sys_status_t sysStatus{};
    sysStatus.voltage_battery = 11850;
    sysStatus.current_battery = -1;
    sysStatus.battery_remaining = -1;
    mavlink_msg_sys_status_encode(1, 1, &message, &sysStatus);
    QVERIFY(vegaPhase5AppendTlogRecord(logFile, baseUs + 10000, message));

    mavlink_gps_raw_int_t gps{};
    gps.fix_type = GPS_FIX_TYPE_3D_FIX;
    gps.lat = 374220000;
    gps.lon = -1220841000;
    gps.alt = 45200;
    gps.vel = 500;
    gps.satellites_visible = 10;
    mavlink_msg_gps_raw_int_encode(1, 1, &message, &gps);
    QVERIFY(vegaPhase5AppendTlogRecord(logFile, baseUs + 20000, message));

    mavlink_global_position_int_t position{};
    position.relative_alt = 3500;
    position.alt = 45200;
    mavlink_msg_global_position_int_encode(1, 1, &message, &position);
    QVERIFY(vegaPhase5AppendTlogRecord(logFile, baseUs + 60000, message));

    mavlink_statustext_t statusText{};
    statusText.severity = MAV_SEVERITY_INFO;
    std::strncpy(reinterpret_cast<char*>(statusText.text), "Phase 5 log analysis", sizeof(statusText.text) - 1);
    mavlink_msg_statustext_encode(1, 1, &message, &statusText);
    QVERIFY(vegaPhase5AppendTlogRecord(logFile, baseUs + 120000, message));

    mavlink_autopilot_version_t version{};
    std::memcpy(version.flight_custom_version, "ARIES020", 8);
    mavlink_msg_autopilot_version_encode(1, 1, &message, &version);
    QVERIFY(vegaPhase5AppendTlogRecord(logFile, baseUs + 130000, message));

    // A five second hole between recorded messages must be reported as a communication gap
    mavlink_msg_heartbeat_encode(1, 1, &message, &heartbeat);
    QVERIFY(vegaPhase5AppendTlogRecord(logFile, baseUs + 5130000, message));
    logFile.close();

    QVERIFY(analyzer->analyzeFile(logPath));
    QVERIFY(analyzer->analysisComplete());
    QVERIFY(analyzer->errorString().isEmpty());
    QVERIFY(analyzer->vegaDetected());
    QCOMPARE(analyzer->fileName(), QStringLiteral("vega_session.tlog"));
    QCOMPARE(analyzer->messageCount(), 7);
    QCOMPARE(analyzer->heartbeatCount(), 2);
    QCOMPARE(analyzer->sysStatusCount(), 1);
    QCOMPARE(analyzer->gnssCount(), 1);
    QCOMPARE(analyzer->statusTextCount(), 1);
    QCOMPARE(analyzer->durationS(), 5);
    QVERIFY(analyzer->timestampsMonotonic());
    QVERIFY(!analyzer->truncated());
    QCOMPARE(analyzer->gapCount(), 1);
    QCOMPARE(analyzer->gaps().size(), 1);
    QVERIFY(qAbs(analyzer->gaps().first().toMap().value(QStringLiteral("durationS")).toDouble() - 5.0) < 0.01);
    QVERIFY(analyzer->batteryMeasured());
    QVERIFY(qAbs(analyzer->batteryMinV() - 11.85) < 0.01);
    QVERIFY(qAbs(analyzer->batteryMaxV() - 11.85) < 0.01);
    QVERIFY(analyzer->groundSpeedMeasured());
    QCOMPARE(analyzer->groundSpeedSampleCount(), 1);
    QVERIFY(qAbs(analyzer->groundSpeedMaxMs() - 5.0) < 0.01);
    QVERIFY(analyzer->altitudeMeasured());
    QVERIFY(qAbs(analyzer->altitudeMinM() - 3.5) < 0.01);
    QCOMPARE(analyzer->lastStatusText(), QStringLiteral("Phase 5 log analysis"));
    QVERIFY(analyzer->summaryText().contains(QStringLiteral("ARIES")));

    // A log left behind by a crash ends mid record: analysis succeeds and reports the limitation
    QFile truncatedFile(logPath);
    QVERIFY(truncatedFile.open(QIODevice::Append));
    QByteArray partialRecord;
    partialRecord.resize(static_cast<qsizetype>(sizeof(quint64)) + 4);
    partialRecord.fill(0);
    QCOMPARE(truncatedFile.write(partialRecord), partialRecord.size());
    truncatedFile.close();

    QVERIFY(analyzer->analyzeFile(logPath));
    QVERIFY(analyzer->truncated());
    QVERIFY(!analyzer->limitationText().isEmpty());
    QCOMPARE(analyzer->messageCount(), 7);

    // Unsupported data is reported, never guessed
    const QString garbagePath = tempDir.filePath(QStringLiteral("not_a_log.tlog"));
    QFile garbageFile(garbagePath);
    QVERIFY(garbageFile.open(QIODevice::WriteOnly));
    garbageFile.write(QByteArray(64, 'x'));
    garbageFile.close();
    QVERIFY(!analyzer->analyzeFile(garbagePath));
    QVERIFY(!analyzer->errorString().isEmpty());
    QVERIFY(!analyzer->analysisComplete());

    QVERIFY(!analyzer->analyzeFile(tempDir.filePath(QStringLiteral("missing.tlog"))));
    QVERIFY(analyzer->errorString().contains(QStringLiteral("Unable to open")));

    analyzer->clear();
    QVERIFY(!analyzer->analysisComplete());
    QCOMPARE(analyzer->messageCount(), 0);
}

void VEGAPluginTest::_testVegaPhase1TruthAndValidation()
{
    _connectMockLink(MAV_AUTOPILOT_GENERIC, MockConfiguration::FailNone, MockConfiguration::OptionVegaAries);
    QVERIFY(_vehicle);
    QVERIFY(waitForParametersReady());

    auto* const vegaPlugin = qobject_cast<VEGAFirmwarePlugin*>(_vehicle->firmwarePlugin());
    auto* const autoPilot = qobject_cast<VEGAAutoPilotPlugin*>(_vehicle->autopilotPlugin());
    QVERIFY(vegaPlugin != nullptr);
    QVERIFY(autoPilot != nullptr);
    VEGACapabilityModel* const caps = autoPilot->capabilities();
    VEGATelemetryModel* const telemetry = autoPilot->telemetry();
    VEGAParameterController* const ctrl = autoPilot->parameterController();
    QVERIFY(caps && telemetry && ctrl);
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->readState(), VEGAParameterController::ReadState::Loaded, TestTimeout::mediumMs());
    ignoreLogMessage("API.QGCApplication.AppMessage", QtDebugMsg,
                     QRegularExpression(QStringLiteral("Vehicle reboot required for changes to take effect")));

    // 1. adjustIncomingMavlinkMessage must only decode INT32-as-float on compId AUTOPILOT1 when param_type == REAL32
    mavlink_param_value_t pv{};
    std::memcpy(pv.param_id, "GYRO_BIAS_X_MDPS", 16);
    pv.param_type = MAV_PARAM_TYPE_INT32;
    const qint32 intPattern = 777;
    std::memcpy(&pv.param_value, &intPattern, sizeof(pv.param_value));
    mavlink_message_t wrongCompMsg{};
    mavlink_msg_param_value_encode(_vehicle->id(), MAV_COMP_ID_CAMERA, &wrongCompMsg, &pv);

    mavlink_param_value_t realPv{};
    std::memcpy(realPv.param_id, "SOME_FLOAT_VAL", 14);
    realPv.param_type = MAV_PARAM_TYPE_REAL32;
    realPv.param_value = 3.25f;
    mavlink_message_t real32Msg{};
    mavlink_msg_param_value_encode(_vehicle->id(), MAV_COMP_ID_AUTOPILOT1, &real32Msg, &realPv);

    mavlink_param_value_t floatIntPv{};
    std::memcpy(floatIntPv.param_id, "GYRO_BIAS_X_MDPS", 16);
    floatIntPv.param_type = MAV_PARAM_TYPE_INT32;
    floatIntPv.param_value = 777.0f;
    mavlink_message_t vegaFloatIntMsg{};
    mavlink_msg_param_value_encode(_vehicle->id(), MAV_COMP_ID_AUTOPILOT1, &vegaFloatIntMsg, &floatIntPv);

    QVERIFY(vegaPlugin->adjustIncomingMavlinkMessage(_vehicle, &wrongCompMsg));
    mavlink_param_value_t decodedWrongComp{};
    mavlink_msg_param_value_decode(&wrongCompMsg, &decodedWrongComp);
    qint32 preservedPattern = 0;
    std::memcpy(&preservedPattern, &decodedWrongComp.param_value, sizeof(preservedPattern));
    QCOMPARE(preservedPattern, 777);

    QVERIFY(vegaPlugin->adjustIncomingMavlinkMessage(_vehicle, &real32Msg));
    mavlink_param_value_t decodedReal32{};
    mavlink_msg_param_value_decode(&real32Msg, &decodedReal32);
    QCOMPARE(decodedReal32.param_value, 3.25f);

    QVERIFY(vegaPlugin->adjustIncomingMavlinkMessage(_vehicle, &vegaFloatIntMsg));
    mavlink_param_value_t decodedVega{};
    mavlink_msg_param_value_decode(&vegaFloatIntMsg, &decodedVega);
    std::memcpy(&preservedPattern, &decodedVega.param_value, sizeof(preservedPattern));
    QCOMPARE(preservedPattern, 777);

    // 2. PREARM_MSK (#252 NAMED_VALUE_INT), SD_STATUS / STOR_SEQ, errors_count1..4, and host seq-gap loss
    _mockLink->setVegaPrearmFailMask(0x0600U);  // RC | BENCH
    _mockLink->setVegaSysErrorCounters(2, 1, 3, 4);
    _mockLink->setVegaBatteryVoltageMv(11850);
    _mockLink->emitVegaTelemetryBurst();

    QTRY_VERIFY_WITH_TIMEOUT(telemetry->prearmMaskValid() && (telemetry->prearmMask() == 0x0600U),
                             TestTimeout::mediumMs());
    QCOMPARE(telemetry->prearmBlockers().size(), 2);
    QCOMPARE(telemetry->prearmBlockers().at(0).toMap().value(QStringLiteral("key")).toString(), QStringLiteral("RC"));
    QCOMPARE(telemetry->prearmBlockers().at(1).toMap().value(QStringLiteral("key")).toString(),
             QStringLiteral("BENCH"));
    QVERIFY(caps->prearmCheckBlocked());
    QCOMPARE(telemetry->sysErrorsCount1(), 2);
    QCOMPARE(telemetry->sysErrorsCount2(), 1);
    QCOMPARE(telemetry->sysErrorsCount3(), 3);
    QCOMPARE(telemetry->sysErrorsCount4(), 4);

    _mockLink->emitVegaNamedValueInt(QStringLiteral("SD_STATUS"), 2);
    _mockLink->emitVegaNamedValueInt(QStringLiteral("STOR_SEQ"), 42);
    QTRY_VERIFY_WITH_TIMEOUT(telemetry->sdStatusValid() && telemetry->storSeqValid(), TestTimeout::mediumMs());
    QCOMPARE(telemetry->sdStatus(), 2);
    QCOMPARE(telemetry->sdStatusLabel(), QStringLiteral("Recording"));
    QCOMPARE(telemetry->storSeq(), 42);

    // Seq-gap injection for host packet-loss counter
    const quint64 prevLoss = telemetry->hostLossCount();
    mavlink_heartbeat_t hb{};
    hb.type = MAV_TYPE_QUADROTOR;
    hb.autopilot = MAV_AUTOPILOT_GENERIC;
    hb.system_status = MAV_STATE_STANDBY;
    mavlink_message_t seqMsg{};
    mavlink_msg_heartbeat_encode(_vehicle->id(), MAV_COMP_ID_AUTOPILOT1, &seqMsg, &hb);
    seqMsg.seq = 10;
    _vehicle->mavlinkMessageReceived(seqMsg);
    seqMsg.seq = 14;  // Gap of 3 (seq 11, 12, 13 missing)
    _vehicle->mavlinkMessageReceived(seqMsg);
    QVERIFY(telemetry->hostLossCount() >= (prevLoss + 3ULL));
    QVERIFY(telemetry->hostLossPercent() > 0.0);

    // 3. VEGACapabilityModel capabilities decoding & snapshot inequality fix
    QSignalSpy capsSpy(caps, &VEGACapabilityModel::capabilitiesChanged);
    mavlink_autopilot_version_t apVer{};
    apVer.capabilities = MAV_PROTOCOL_CAPABILITY_MISSION_INT | MAV_PROTOCOL_CAPABILITY_COMMAND_INT |
                         MAV_PROTOCOL_CAPABILITY_PARAM_ENCODE_BYTEWISE | MAV_PROTOCOL_CAPABILITY_FTP;
    std::memcpy(apVer.flight_custom_version, "ARIES020", 8);
    mavlink_message_t apVerMsg{};
    mavlink_msg_autopilot_version_encode(_vehicle->id(), MAV_COMP_ID_AUTOPILOT1, &apVerMsg, &apVer);
    _vehicle->mavlinkMessageReceived(apVerMsg);
    QTRY_VERIFY_WITH_TIMEOUT(capsSpy.count() >= 1, TestTimeout::mediumMs());
    QVERIFY(caps->mavlinkCapabilitiesSummary().contains(QStringLiteral("PARAM_ENCODE_BYTEWISE")));
    QVERIFY(caps->mavlinkCapabilitiesSummary().contains(QStringLiteral("FTP")));

    // 4. Live BATT_* parameter thresholds update VEGATelemetryModel dynamically
    QVERIFY(ctrl->applyParameterValue(QStringLiteral("BATT_WARN_LO_MV"), QStringLiteral("12000")));
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("BATT_WARN_LO_MV"))->confirmedValue(), 12000,
                              TestTimeout::mediumMs());
    QTRY_VERIFY_WITH_TIMEOUT(!ctrl->writeInProgress(), TestTimeout::mediumMs());
    // 11.85 V < 12.00 V warning low must transition powerHealthState to Warning automatically
    QTRY_COMPARE_WITH_TIMEOUT(telemetry->powerHealthState(), VEGATelemetryModel::PowerHealthState::Warning,
                              TestTimeout::mediumMs());
    QVERIFY(qAbs(telemetry->powerWarnLowV() - 12.0) < 0.01);

    // 5. Dirty count & cross-parameter validation (BATT_* ordering, ATT_ACC_*, unique RC_MAP_*)
    ctrl->setDraftText(QStringLiteral("BATT_WARN_LO_MV"), QStringLiteral("11000"));
    QCOMPARE(ctrl->dirtyCount(), 1);
    QVERIFY(ctrl->hasDirtyParameters());
    ctrl->revertDraft(QStringLiteral("BATT_WARN_LO_MV"));
    QCOMPARE(ctrl->dirtyCount(), 0);

    QVERIFY(!ctrl->applyParameterValue(QStringLiteral("BATT_WARN_LO_MV"), QStringLiteral("13000")));
    ctrl->revertDraft(QStringLiteral("BATT_WARN_LO_MV"));
    QVERIFY(!ctrl->applyParameterValue(QStringLiteral("ATT_ACC_MIN_MG"), QStringLiteral("1300")));
    ctrl->revertDraft(QStringLiteral("ATT_ACC_MIN_MG"));
    QVERIFY(!ctrl->applyParameterValue(QStringLiteral("RC_MAP_ROLL"), QStringLiteral("2")));  // PITCH defaults to 2
    ctrl->revertDraft(QStringLiteral("RC_MAP_ROLL"));

    // 6. Stale timeout clears cached telemetry readouts while link remains active
    _mockLink->setVegaTelemetrySuspended(true);
    telemetry->setStaleTimeoutMs(120);
    QTRY_VERIFY_WITH_TIMEOUT(telemetry->telemetryStale(), TestTimeout::mediumMs());
    QVERIFY(telemetry->linkActive());
    QVERIFY(!telemetry->batteryVoltageValid());
    QVERIFY(!telemetry->imuTelemetryValid());
    QVERIFY(!telemetry->prearmMaskValid());
    QCOMPARE(telemetry->powerHealthState(), VEGATelemetryModel::PowerHealthState::Unknown);
}

void VEGAPluginTest::_testVegaPhase2PersistenceImportExportAndRotation()
{
    _connectMockLink(MAV_AUTOPILOT_GENERIC, MockConfiguration::FailNone, MockConfiguration::OptionVegaAries);
    QVERIFY(_vehicle);
    QVERIFY(waitForParametersReady());

    auto* const autoPilot = qobject_cast<VEGAAutoPilotPlugin*>(_vehicle->autopilotPlugin());
    QVERIFY(autoPilot != nullptr);
    VEGACapabilityModel* const caps = autoPilot->capabilities();
    VEGATelemetryModel* const telemetry = autoPilot->telemetry();
    VEGAParameterController* const ctrl = autoPilot->parameterController();
    QVERIFY(caps && telemetry && ctrl);
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->readState(), VEGAParameterController::ReadState::Loaded, TestTimeout::mediumMs());
    ignoreLogMessage("API.QGCApplication.AppMessage", QtDebugMsg,
                     QRegularExpression(QStringLiteral("Vehicle reboot required for changes to take effect")));

    // 1. Initial Phase 2 state: CAL_VOLATILE == 0 (U5 active), STOR_SEQ == 0, PREARM_MSK 0x0800 fallback decoded
    QVERIFY(!ctrl->calVolatile());
    QCOMPARE(ctrl->storSeq(), 0);
    _mockLink->emitVegaTelemetryBurst();
    QTRY_VERIFY_WITH_TIMEOUT(telemetry->prearmMaskValid() && telemetry->prearmStorageFallback(),
                             TestTimeout::mediumMs());
    QVERIFY(!telemetry->prearmRebootRequired());

    const QVariantList fallbackBlockers = VEGATelemetryModel::decodePrearmMask(0x1800U);
    QCOMPARE(fallbackBlockers.size(), 2);
    QCOMPARE(fallbackBlockers.at(0).toMap().value(QStringLiteral("key")).toString(), QStringLiteral("STORAGE"));
    QCOMPARE(fallbackBlockers.at(1).toMap().value(QStringLiteral("key")).toString(), QStringLiteral("REBOOT"));

    // 2. Unsupported BRD_ROT enum (1 = Yaw 45) is rejected; supported rotation (2 = Yaw 90) sets 0x1000 & rebootPending
    QVERIFY(!ctrl->applyParameterValue(QStringLiteral("BRD_ROT"), QStringLiteral("1")));
    ctrl->revertDraft(QStringLiteral("BRD_ROT"));

    QVERIFY(ctrl->applyParameterValue(QStringLiteral("IMU_WARMUP"), QStringLiteral("12")));
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("IMU_WARMUP"))->confirmedValue(), 12,
                              TestTimeout::mediumMs());
    QTRY_VERIFY_WITH_TIMEOUT(!ctrl->writeInProgress(), TestTimeout::mediumMs());

    QVERIFY(ctrl->applyParameterValue(QStringLiteral("BRD_ROT"), QStringLiteral("2")));
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("BRD_ROT"))->confirmedValue(), 2,
                              TestTimeout::mediumMs());
    QTRY_VERIFY_WITH_TIMEOUT(!ctrl->writeInProgress(), TestTimeout::mediumMs());

    VEGAParameterEntry* const brdRotEntry = ctrl->entryForName(QStringLiteral("BRD_ROT"));
    QVERIFY(brdRotEntry->flashDirty());
    QVERIFY(brdRotEntry->rebootPending());
    QCOMPARE(brdRotEntry->storageStateLabel(), QStringLiteral("Reboot Req."));
    QCOMPARE(ctrl->flashDirtyCount(), 2);
    QCOMPARE(ctrl->rebootRequiredCount(), 1);
    QVERIFY(ctrl->hasRebootRequired());
    QVERIFY(ctrl->canSaveToFlash());

    _mockLink->emitVegaTelemetryBurst();
    QTRY_VERIFY_WITH_TIMEOUT(telemetry->prearmRebootRequired(), TestTimeout::mediumMs());

    // 3. Armed Save to Flash is denied cleanly by firmware / controller
    _mockLink->setArmed(true);
    _mockLink->emitVegaTelemetryBurst();
    QTRY_VERIFY_WITH_TIMEOUT(_vehicle->armed(), TestTimeout::mediumMs());
    QVERIFY(!ctrl->canSaveToFlash());

    QSignalSpy cmdSpy(_vehicle, &Vehicle::mavCommandResult);
    QVERIFY(cmdSpy.isValid());
    _vehicle->sendMavCommand(_vehicle->defaultComponentId(), MAV_CMD_PREFLIGHT_STORAGE, false, 1.0f);
    QTRY_VERIFY_WITH_TIMEOUT(cmdSpy.count() >= 1, TestTimeout::mediumMs());
    QCOMPARE(cmdSpy.last().at(3).toInt(), static_cast<int>(MAV_RESULT_DENIED));

    _mockLink->setArmed(false);
    _mockLink->emitVegaTelemetryBurst();
    QTRY_VERIFY_WITH_TIMEOUT(!_vehicle->armed(), TestTimeout::mediumMs());
    QVERIFY(ctrl->canSaveToFlash());

    // 4. Disarmed Save to Flash commits params, increments STOR_SEQ == 1, clears 0x0800 fallback & flashDirty
    QVERIFY(ctrl->saveParametersToFlash());
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->storSeq(), 1, TestTimeout::mediumMs());
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->flashDirtyCount(), 0, TestTimeout::mediumMs());
    _mockLink->emitVegaTelemetryBurst();
    QTRY_VERIFY_WITH_TIMEOUT(!telemetry->prearmStorageFallback(), TestTimeout::mediumMs());
    QCOMPARE(caps->storSeq(), 1);

    // 5. Simulate reboot -> flash-saved values survive reboot and 0x1000 clears
    _mockLink->simulateVegaReboot();
    ctrl->refreshParameters();
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->readState(), VEGAParameterController::ReadState::Loaded, TestTimeout::mediumMs());
    ignoreLogMessage("API.QGCApplication.AppMessage", QtDebugMsg,
                     QRegularExpression(QStringLiteral("Vehicle reboot required for changes to take effect")));
    QCOMPARE(ctrl->entryForName(QStringLiteral("IMU_WARMUP"))->confirmedValue(), 12);
    QCOMPARE(ctrl->entryForName(QStringLiteral("BRD_ROT"))->confirmedValue(), 2);
    QCOMPARE(ctrl->storSeq(), 1);
    _mockLink->emitVegaTelemetryBurst();
    QTRY_VERIFY_WITH_TIMEOUT(!telemetry->prearmRebootRequired(), TestTimeout::mediumMs());

    // 6. Export (.params & .json) -> mutate RAM -> Preview Diff + Apply Import restores exported state
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString paramsPath = tempDir.filePath(QStringLiteral("vega_export.params"));
    const QString jsonPath = tempDir.filePath(QStringLiteral("vega_export.json"));
    QVERIFY(ctrl->exportParametersToFile(paramsPath));
    QVERIFY(ctrl->exportParametersToFile(jsonPath));

    QVERIFY(ctrl->applyParameterValue(QStringLiteral("IMU_POLL_MS"), QStringLiteral("40")));
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("IMU_POLL_MS"))->confirmedValue(), 40,
                              TestTimeout::mediumMs());
    QTRY_VERIFY_WITH_TIMEOUT(!ctrl->writeInProgress(), TestTimeout::mediumMs());

    const int diffs = ctrl->previewImportFromFile(jsonPath);
    QCOMPARE(diffs, 1);
    QCOMPARE(ctrl->importValidCount(), 1);
    QCOMPARE(ctrl->importInvalidCount(), 0);
    QCOMPARE(ctrl->importPreviewItems().first().toMap().value(QStringLiteral("name")).toString(),
             QStringLiteral("IMU_POLL_MS"));

    QSignalSpy importSpy(ctrl, &VEGAParameterController::importCompleted);
    QVERIFY(ctrl->applyImportedParameters());
    QTRY_VERIFY_WITH_TIMEOUT(importSpy.count() >= 1, TestTimeout::mediumMs());
    QCOMPARE(importSpy.last().at(0).toInt(), 1);
    QCOMPARE(importSpy.last().at(1).toInt(), 0);
    QCOMPARE(ctrl->entryForName(QStringLiteral("IMU_POLL_MS"))->confirmedValue(), 20);

    // 7. Reset Defaults restores RAM defaults without erasing flash, and Reload restores U5 flash values
    QVERIFY(ctrl->resetParametersToDefaults());
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("IMU_WARMUP"))->confirmedValue(), 4,
                              TestTimeout::mediumMs());
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("BRD_ROT"))->confirmedValue(), 0,
                              TestTimeout::mediumMs());
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->readState(), VEGAParameterController::ReadState::Loaded, TestTimeout::mediumMs());
    QCOMPARE(ctrl->storSeq(), 1);
    QCOMPARE(ctrl->entryForName(QStringLiteral("IMU_WARMUP"))->flashValue(), 12);
    QVERIFY(ctrl->flashDirtyCount() >= 2);

    QVERIFY(ctrl->reloadParametersFromFlash());
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("IMU_WARMUP"))->confirmedValue(), 12,
                              TestTimeout::mediumMs());
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("BRD_ROT"))->confirmedValue(), 2,
                              TestTimeout::mediumMs());
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->readState(), VEGAParameterController::ReadState::Loaded, TestTimeout::mediumMs());
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->flashDirtyCount(), 0, TestTimeout::mediumMs());
}

void VEGAPluginTest::_testVegaPhase3CalibrationRadioPowerModesSafety()
{
    _connectMockLink(MAV_AUTOPILOT_GENERIC, MockConfiguration::FailNone, MockConfiguration::OptionVegaAries);
    QVERIFY(_vehicle);
    QVERIFY(waitForParametersReady());

    auto* const autoPilot = qobject_cast<VEGAAutoPilotPlugin*>(_vehicle->autopilotPlugin());
    QVERIFY(autoPilot != nullptr);
    VEGACapabilityModel* const caps = autoPilot->capabilities();
    VEGATelemetryModel* const telemetry = autoPilot->telemetry();
    VEGAParameterController* const ctrl = autoPilot->parameterController();
    VEGACalibrationController* const calCtrl = autoPilot->calibrationController();
    QVERIFY(caps && telemetry && ctrl && calCtrl);
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->readState(), VEGAParameterController::ReadState::Loaded, TestTimeout::mediumMs());

    // 1. AUTOPILOT_VERSION advertises MISSION_FENCE (16384) and keeps COMPASS_CALIBRATION cleared
    QVERIFY(caps->missionFenceSupported());
    QVERIFY((_vehicle->capabilityBits() & MAV_PROTOCOL_CAPABILITY_MISSION_FENCE) != 0ULL);
    QVERIFY((_vehicle->capabilityBits() & MAV_PROTOCOL_CAPABILITY_COMPASS_CALIBRATION) == 0ULL);

    // 2. DO_SET_MODE (176) honors sensor prerequisites: Loiter rejected without GNSS, Alt Hold & Loiter accepted with
    // fix
    _mockLink->setVegaSensorHealth(true, true, false, false);
    _mockLink->emitVegaTelemetryBurst();

    QSignalSpy cmdSpy(_vehicle, &Vehicle::mavCommandResult);
    QVERIFY(cmdSpy.isValid());
    _vehicle->sendMavCommand(_vehicle->defaultComponentId(), MAV_CMD_DO_SET_MODE, false,
                             static_cast<float>(MAV_MODE_FLAG_CUSTOM_MODE_ENABLED), 2.0f);
    QTRY_VERIFY_WITH_TIMEOUT(cmdSpy.count() >= 1, TestTimeout::mediumMs());
    QCOMPARE(cmdSpy.last().at(3).toInt(), static_cast<int>(MAV_RESULT_TEMPORARILY_REJECTED));
    QCOMPARE(telemetry->customMode(), 0U);

    cmdSpy.clear();
    _vehicle->setFlightMode(QStringLiteral("Alt Hold"));
    QTRY_COMPARE_WITH_TIMEOUT(telemetry->customMode(), 1U, TestTimeout::mediumMs());
    QCOMPARE(_vehicle->flightMode(), QStringLiteral("Alt Hold"));

    _mockLink->setVegaSensorHealth(true, true, true, true);
    _mockLink->emitVegaTelemetryBurst();
    _vehicle->setFlightMode(QStringLiteral("Loiter"));
    QTRY_COMPARE_WITH_TIMEOUT(telemetry->customMode(), 2U, TestTimeout::mediumMs());
    QCOMPARE(_vehicle->flightMode(), QStringLiteral("Loiter"));

    // Verify MODE_CH & MODE_SLOT* parameter edits
    QVERIFY(ctrl->applyParameterValue(QStringLiteral("MODE_SLOT3"), QStringLiteral("5")));
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("MODE_SLOT3"))->confirmedValue(), 5,
                              TestTimeout::mediumMs());
    QTRY_VERIFY_WITH_TIMEOUT(!ctrl->writeInProgress(), TestTimeout::mediumMs());

    // 3. Sensor Calibration Workflows: Gyro, Baro, Level Horizon, 6-Pos Accel, Cancel (#80), and Mag UNSUPPORTED
    QVERIFY(calCtrl->startGyroCalibration());
    QTRY_COMPARE_WITH_TIMEOUT(calCtrl->phaseState(), static_cast<int>(VEGACalibrationController::Completed),
                              TestTimeout::mediumMs());
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("GYRO_BIAS_X_MDPS"))->confirmedValue(), 120,
                              TestTimeout::mediumMs());

    QVERIFY(calCtrl->startLevelHorizon());
    QTRY_COMPARE_WITH_TIMEOUT(calCtrl->phaseState(), static_cast<int>(VEGACalibrationController::Completed),
                              TestTimeout::mediumMs());
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("TRIM_ROLL_MDEG"))->confirmedValue(), 150,
                              TestTimeout::mediumMs());

    // Barometer calibration then cancel mid-flight with #80 COMMAND_CANCEL
    telemetry->clearHealthLog();
    QVERIFY(calCtrl->startBaroCalibration());
    QVERIFY(calCtrl->active());
    calCtrl->cancelCalibration();
    QCOMPARE(calCtrl->phaseState(), static_cast<int>(VEGACalibrationController::Cancelled));
    QVERIFY(!calCtrl->active());
    QTRY_VERIFY_WITH_TIMEOUT(
        (telemetry->healthLogCount() >= 1) && telemetry->healthLog()
                                                  .first()
                                                  .toMap()
                                                  .value(QStringLiteral("text"))
                                                  .toString()
                                                  .contains(QStringLiteral("Calibration cancelled")),
        TestTimeout::mediumMs());

    // 6-position Accel Calibration via MAV_CMD_ACCELCAL_VEHICLE_POS (42429)
    QVERIFY(calCtrl->startAccelCalibration());
    QTRY_COMPARE_WITH_TIMEOUT(calCtrl->phaseState(), static_cast<int>(VEGACalibrationController::WaitingForStep),
                              TestTimeout::mediumMs());
    for (int step = 0; step < 6; ++step) {
        QCOMPARE(calCtrl->accelStep(), step);
        QVERIFY(calCtrl->confirmAccelPosition());
        if (step < 5) {
            QTRY_COMPARE_WITH_TIMEOUT(calCtrl->accelStep(), step + 1, TestTimeout::mediumMs());
        }
    }
    QTRY_COMPARE_WITH_TIMEOUT(calCtrl->phaseState(), static_cast<int>(VEGACalibrationController::Completed),
                              TestTimeout::mediumMs());
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("ACC_SCL_X_MP"))->confirmedValue(), 1002,
                              TestTimeout::mediumMs());

    // Magnetometer calibration command rejected with UNSUPPORTED
    cmdSpy.clear();
    _vehicle->sendMavCommand(_vehicle->defaultComponentId(), MAV_CMD_DO_START_MAG_CAL, false, 0.0f);
    QTRY_VERIFY_WITH_TIMEOUT(cmdSpy.count() >= 1, TestTimeout::mediumMs());
    QCOMPARE(cmdSpy.last().at(3).toInt(), static_cast<int>(MAV_RESULT_UNSUPPORTED));

    // 4. Radio Calibration: span < 400 us & duplicate axis rejection, then valid capture -> RC1..4_* saved
    _mockLink->setVegaRcChannels({1450, 1450, 1450, 1450, 1500, 1500, 1500, 1500});
    _mockLink->emitVegaTelemetryBurst();
    QTRY_VERIFY_WITH_TIMEOUT(telemetry->rcTelemetryValid() && (telemetry->rcRawCount() == 8), TestTimeout::mediumMs());

    QVERIFY(calCtrl->startRadioCalibration());
    _mockLink->emitVegaTelemetryBurst();
    QTRY_VERIFY_WITH_TIMEOUT((telemetry->prearmMask() & 0x0008U) != 0U, TestTimeout::mediumMs());
    QVERIFY2(
        calCtrl->active(),
        qPrintable(QStringLiteral(
                       "Radio cal stopped unexpectedly: status='%1' err='%2' rcValid=%3 rcCount=%4 stale=%5 link=%6")
                       .arg(calCtrl->statusText(), calCtrl->errorText())
                       .arg(telemetry->rcTelemetryValid())
                       .arg(telemetry->rcRawCount())
                       .arg(telemetry->telemetryStale())
                       .arg(telemetry->linkActive())));
    QVERIFY(!calCtrl->radioRangeValid());
    QVERIFY(!calCtrl->captureRadioTrimAndFinish());  // span < 400 us rejected

    // Drive full stick extremes across CH1..CH4 then return to center trim
    _mockLink->setVegaRcChannels({1020, 1010, 990, 1030, 1500, 1500, 1500, 1500});
    _mockLink->emitVegaTelemetryBurst();
    QTRY_VERIFY_WITH_TIMEOUT((telemetry->rcChannels().size() >= 4) && (telemetry->rcChannels().at(0).toInt() == 1020),
                             TestTimeout::mediumMs());
    QTRY_COMPARE_WITH_TIMEOUT(calCtrl->radioMinUs().at(0).toInt(), 1020, TestTimeout::mediumMs());

    _mockLink->setVegaRcChannels({1980, 1990, 2000, 1970, 1500, 1500, 1500, 1500});
    _mockLink->emitVegaTelemetryBurst();
    QTRY_VERIFY_WITH_TIMEOUT(calCtrl->radioMaxUs().at(0).toInt() == 1980, TestTimeout::mediumMs());

    _mockLink->setVegaRcChannels({1505, 1495, 1500, 1510, 1500, 1500, 1500, 1500});
    _mockLink->emitVegaTelemetryBurst();
    QTRY_VERIFY_WITH_TIMEOUT(calCtrl->radioTrimUs().at(0).toInt() == 1505, TestTimeout::mediumMs());
    QVERIFY(calCtrl->radioRangeValid());
    QVERIFY(calCtrl->captureRadioTrimAndFinish());
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("RC1_MIN"))->confirmedValue(), 1020,
                              TestTimeout::mediumMs());
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("RC1_MAX"))->confirmedValue(), 1980,
                              TestTimeout::mediumMs());
    QTRY_VERIFY_WITH_TIMEOUT(!ctrl->writeInProgress(), TestTimeout::mediumMs());

    // Cross-param guard: RC1_MAX - RC1_MIN < 400 us span must reject cleanly
    QVERIFY(ctrl->applyParameterValue(QStringLiteral("RC1_MIN"), QStringLiteral("1350")));
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("RC1_MIN"))->confirmedValue(), 1350,
                              TestTimeout::mediumMs());
    QTRY_VERIFY_WITH_TIMEOUT(!ctrl->writeInProgress(), TestTimeout::mediumMs());
    QVERIFY(!ctrl->applyParameterValue(QStringLiteral("RC1_MAX"), QStringLiteral("1600")));
    ctrl->revertDraft(QStringLiteral("RC1_MAX"));

    // 5. Power Multimeter Divider Trim: BATT_ADC_FS_MV * (measured_V / reported_V)
    _mockLink->setVegaBatteryVoltageMv(12000);
    _mockLink->emitVegaTelemetryBurst();
    QTRY_VERIFY_WITH_TIMEOUT(telemetry->batteryVoltageValid() && qAbs(telemetry->batteryVoltageV() - 12.0) < 0.05,
                             TestTimeout::mediumMs());
    // Default BATT_ADC_FS_MV=13200; measured=12.60 V over reported=12.00 V -> 13200 * 1.05 = 13860 mV
    QCOMPARE(calCtrl->previewVoltageDividerFullScaleMv(12.60), 13860);
    QVERIFY(calCtrl->applyVoltageDividerTrim(12.60));
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("BATT_ADC_FS_MV"))->confirmedValue(), 13860,
                              TestTimeout::mediumMs());
    QTRY_VERIFY_WITH_TIMEOUT(!ctrl->writeInProgress(), TestTimeout::mediumMs());

    // 6. Safety Failsafe & Circular Geofence params
    QVERIFY(ctrl->applyParameterValue(QStringLiteral("FS_RC_MS"), QStringLiteral("1500")));
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("FS_RC_MS"))->confirmedValue(), 1500,
                              TestTimeout::mediumMs());
    QTRY_VERIFY_WITH_TIMEOUT(!ctrl->writeInProgress(), TestTimeout::mediumMs());

    QVERIFY(ctrl->applyParameterValue(QStringLiteral("FENCE_ENABLE"), QStringLiteral("1")));
    QTRY_COMPARE_WITH_TIMEOUT(ctrl->entryForName(QStringLiteral("FENCE_ENABLE"))->confirmedValue(), 1,
                              TestTimeout::mediumMs());
    QTRY_VERIFY_WITH_TIMEOUT(!ctrl->writeInProgress(), TestTimeout::mediumMs());
}

void VEGAPluginTest::_testVegaPhase4MotorsArmingTuningLogsAndFlasher()
{
    _connectMockLink(MAV_AUTOPILOT_GENERIC, MockConfiguration::FailNone, MockConfiguration::OptionVegaAries);
    QVERIFY(_vehicle);
    QVERIFY(waitForParametersReady());

    auto* const autoPilot = qobject_cast<VEGAAutoPilotPlugin*>(_vehicle->autopilotPlugin());
    QVERIFY(autoPilot != nullptr);
    VEGAParameterController* const paramCtrl = autoPilot->parameterController();
    VEGACapabilityModel* const caps = autoPilot->capabilities();
    VEGATelemetryModel* const telemetry = autoPilot->telemetry();
    VEGAMotorController* const motorCtrl = autoPilot->motorController();
    VEGATuningController* const tuningCtrl = autoPilot->tuningController();
    VEGAOnboardLogController* const logCtrl = autoPilot->onboardLogController();
    VEGAFlasherController* const flasherCtrl = autoPilot->flasherController();
    QVERIFY(paramCtrl && caps && telemetry && motorCtrl && tuningCtrl && logCtrl && flasherCtrl);

    // 1. AUTOPILOT_VERSION advertises FLIGHT_TERMINATION (2048 -> 0x2680D) and PID_SUPPORTED == 1
    QCOMPARE(paramCtrl->loadedCount(), 168);
    QVERIFY(caps->flightTerminationSupported());
    QVERIFY(tuningCtrl->pidSupported());
    QCOMPARE(caps->tuningState(), VEGACapabilityModel::CapabilityState::Available);
    QVERIFY(motorCtrl->pwmOperational());
    QVERIFY(!motorCtrl->motorEnable());
    QVERIFY(!motorCtrl->propConfirmed());
    QVERIFY(!motorCtrl->canTestMotors());

    // 2. Motor test triple-interlock & auto-reset on exit / arming
    QVERIFY(!motorCtrl->runMotorTest(1));  // Blocked: prop not confirmed & MOTOR_ENABLE = 0
    motorCtrl->setPropConfirmed(true);
    QVERIFY(motorCtrl->propConfirmed());
    QVERIFY(!motorCtrl->canTestMotors());  // Still blocked because MOTOR_ENABLE = 0

    QVERIFY(paramCtrl->applyParameterValue(QStringLiteral("MOTOR_ENABLE"), QStringLiteral("1")));
    QTRY_COMPARE_WITH_TIMEOUT(paramCtrl->entryForName(QStringLiteral("MOTOR_ENABLE"))->confirmedValue(), 1,
                              TestTimeout::mediumMs());
    QTRY_VERIFY_WITH_TIMEOUT(!paramCtrl->writeInProgress(), TestTimeout::mediumMs());
    QTRY_VERIFY_WITH_TIMEOUT(motorCtrl->canTestMotors(), TestTimeout::mediumMs());

    // Run single motor test + sequence test + verify SERVO_OUTPUT_RAW feedback
    motorCtrl->setTestPercent(15);
    motorCtrl->setTestSeconds(2);
    QSignalSpy cmdSpy(_vehicle, &Vehicle::mavCommandResult);
    QVERIFY(motorCtrl->runMotorTest(1));
    QTRY_VERIFY_WITH_TIMEOUT(cmdSpy.count() >= 1, TestTimeout::mediumMs());
    QCOMPARE(cmdSpy.last().at(2).toInt(), static_cast<int>(MAV_CMD_DO_MOTOR_TEST));
    QCOMPARE(cmdSpy.last().at(3).toInt(), static_cast<int>(MAV_RESULT_ACCEPTED));
    QTRY_VERIFY_WITH_TIMEOUT(telemetry->servoTelemetryValid() && (telemetry->servoOutputs().at(0).toInt() > 1100),
                             TestTimeout::mediumMs());

    cmdSpy.clear();
    QVERIFY(motorCtrl->runSequenceTest());
    QTRY_VERIFY_WITH_TIMEOUT(cmdSpy.count() >= 1, TestTimeout::mediumMs());
    QCOMPARE(cmdSpy.last().at(3).toInt(), static_cast<int>(MAV_RESULT_ACCEPTED));

    // Direct 209 exceeding MOT_TEST_MAX_PCT (20%) must reject
    cmdSpy.clear();
    _vehicle->sendMavCommand(_vehicle->defaultComponentId(), MAV_CMD_DO_MOTOR_TEST, false, 1.0f, 0.0f, 25.0f, 1.0f);
    QTRY_VERIFY_WITH_TIMEOUT(cmdSpy.count() >= 1, TestTimeout::mediumMs());
    QCOMPARE(cmdSpy.last().at(3).toInt(), static_cast<int>(MAV_RESULT_DENIED));

    motorCtrl->stopAllMotors();
    QTRY_VERIFY_WITH_TIMEOUT(_mockLink->vegaMotorTestActiveMask() == 0, TestTimeout::mediumMs());

    // Exit Motors page auto-resets propConfirmed -> false
    motorCtrl->onPageDeactivated();
    QVERIFY(!motorCtrl->propConfirmed());
    QVERIFY(!motorCtrl->canTestMotors());

    // 3. Arming, Force-Arm (21196), Flight Commands (22/21/20), Abort/Flight Termination (185), SetCurrent (#41)
    cmdSpy.clear();
    _vehicle->sendMavCommand(_vehicle->defaultComponentId(), MAV_CMD_COMPONENT_ARM_DISARM, false, 1.0f, 0.0f);
    QTRY_VERIFY_WITH_TIMEOUT(cmdSpy.count() >= 1, TestTimeout::mediumMs());
    QCOMPARE(cmdSpy.last().at(3).toInt(), static_cast<int>(MAV_RESULT_DENIED));  // FLIGHT_UNLOCK=0 & PREARM_MSK != 0

    // Reconfirm prop-off before testing armed auto-reset
    motorCtrl->setPropConfirmed(true);
    QVERIFY(motorCtrl->propConfirmed());

    // Force-Arm bypasses prearm mask (21196)
    cmdSpy.clear();
    _vehicle->sendMavCommand(_vehicle->defaultComponentId(), MAV_CMD_COMPONENT_ARM_DISARM, false, 1.0f, 21196.0f);
    QTRY_VERIFY_WITH_TIMEOUT(cmdSpy.count() >= 1, TestTimeout::mediumMs());
    QCOMPARE(cmdSpy.last().at(3).toInt(), static_cast<int>(MAV_RESULT_ACCEPTED));
    QTRY_VERIFY_WITH_TIMEOUT(_vehicle->armed(), TestTimeout::mediumMs());
    QTRY_VERIFY_WITH_TIMEOUT(!motorCtrl->propConfirmed(), TestTimeout::mediumMs());  // Auto-reset on arming

    // Emergency Flight Termination (185) disarms and cuts PWMs
    cmdSpy.clear();
    _vehicle->sendMavCommand(_vehicle->defaultComponentId(), MAV_CMD_DO_FLIGHTTERMINATION, false, 1.0f);
    QTRY_VERIFY_WITH_TIMEOUT(cmdSpy.count() >= 1, TestTimeout::mediumMs());
    QCOMPARE(cmdSpy.last().at(3).toInt(), static_cast<int>(MAV_RESULT_ACCEPTED));
    QTRY_VERIFY_WITH_TIMEOUT(!_vehicle->armed(), TestTimeout::mediumMs());

    // Normal Arm with FLIGHT_UNLOCK = 1 and PREARM_MSK = 0x0000 -> Takeoff (22), Land (21), RTL (20)
    _mockLink->setVegaGnssFix(GPS_FIX_TYPE_3D_FIX, 12, 12.9716, 77.5946, 920.0, 0.5);
    _mockLink->setVegaPrearmFailMask(0U);
    QVERIFY(paramCtrl->applyParameterValue(QStringLiteral("FLIGHT_UNLOCK"), QStringLiteral("1")));
    QTRY_COMPARE_WITH_TIMEOUT(paramCtrl->entryForName(QStringLiteral("FLIGHT_UNLOCK"))->confirmedValue(), 1,
                              TestTimeout::mediumMs());
    QTRY_VERIFY_WITH_TIMEOUT(!paramCtrl->writeInProgress(), TestTimeout::mediumMs());
    _mockLink->emitVegaTelemetryBurst();
    QTRY_COMPARE_WITH_TIMEOUT(telemetry->prearmMask(), 0U, TestTimeout::mediumMs());

    cmdSpy.clear();
    _vehicle->sendMavCommand(_vehicle->defaultComponentId(), MAV_CMD_COMPONENT_ARM_DISARM, false, 1.0f, 0.0f);
    QTRY_VERIFY_WITH_TIMEOUT(cmdSpy.count() >= 1, TestTimeout::mediumMs());
    QCOMPARE(cmdSpy.last().at(3).toInt(), static_cast<int>(MAV_RESULT_ACCEPTED));
    QTRY_VERIFY_WITH_TIMEOUT(_vehicle->armed(), TestTimeout::mediumMs());

    cmdSpy.clear();
    _vehicle->guidedModeTakeoff(3.0);
    QTRY_COMPARE_WITH_TIMEOUT(_vehicle->flightMode(), QStringLiteral("Takeoff"), TestTimeout::mediumMs());

    _vehicle->guidedModeRTL(false);
    QTRY_COMPARE_WITH_TIMEOUT(_vehicle->flightMode(), QStringLiteral("RTL"), TestTimeout::mediumMs());

    _vehicle->guidedModeLand();
    QTRY_COMPARE_WITH_TIMEOUT(_vehicle->flightMode(), QStringLiteral("Land"), TestTimeout::mediumMs());

    _vehicle->sendMavCommand(_vehicle->defaultComponentId(), MAV_CMD_COMPONENT_ARM_DISARM, false, 0.0f, 0.0f);
    QTRY_VERIFY_WITH_TIMEOUT(!_vehicle->armed(), TestTimeout::mediumMs());

    // Mission upload + MISSION_SET_CURRENT (#41) (item 0 is skipped home when sendHomePositionToVehicle() is false;
    // PlanManager owns the MissionItem pointers passed to writeMissionItems).
    QList<MissionItem*> uploadItems;
    uploadItems.append(new MissionItem(0, MAV_CMD_NAV_WAYPOINT, MAV_FRAME_GLOBAL_RELATIVE_ALT, 0, 0, 0, 0, 12.9710,
                                       77.5940, 0.0, true, false, _vehicle));
    uploadItems.append(new MissionItem(1, MAV_CMD_NAV_WAYPOINT, MAV_FRAME_GLOBAL_RELATIVE_ALT, 0, 0, 0, 0, 12.9716,
                                       77.5946, 20.0, true, false, _vehicle));
    uploadItems.append(new MissionItem(2, MAV_CMD_NAV_WAYPOINT, MAV_FRAME_GLOBAL_RELATIVE_ALT, 0, 0, 0, 0, 12.9726,
                                       77.5956, 25.0, true, false, _vehicle));
    QSignalSpy missionSentSpy(_vehicle->missionManager(), &MissionManager::sendComplete);
    _vehicle->missionManager()->writeMissionItems(uploadItems);
    QTRY_VERIFY_WITH_TIMEOUT(missionSentSpy.count() >= 1, TestTimeout::longMs());
    QVERIFY(!missionSentSpy.last().at(0).toBool());

    // Vehicle::setCurrentMissionSequence decrements seq by 1 when sendHomePositionToVehicle() is false,
    // so UI index 2 targets MAVLink mission sequence 1.
    _vehicle->setCurrentMissionSequence(2);
    QTRY_COMPARE_WITH_TIMEOUT(_vehicle->missionManager()->currentIndex(), 1, TestTimeout::mediumMs());

    // 4. Tuning: On-demand #83 stream, commit-on-apply + Undo Last Tune, stop stream on exit
    tuningCtrl->onPageActivated();
    QTRY_VERIFY_WITH_TIMEOUT(_mockLink->vegaAttitudeTargetStreamEnabled(), TestTimeout::mediumMs());
    _mockLink->setVegaRateSetpointsDegS(45.0f, -15.0f, 5.0f);
    _mockLink->emitVegaTelemetryBurst();
    QTRY_VERIFY_WITH_TIMEOUT(tuningCtrl->setpointActive() && (tuningCtrl->sampleCount() >= 1), TestTimeout::mediumMs());
    QVERIFY(qAbs(telemetry->rateSetpointRollDegS() - 45.0) < 0.2);

    QVERIFY(tuningCtrl->commitParameter(QStringLiteral("PID_ROLL_KP_MP"), 42));
    QTRY_COMPARE_WITH_TIMEOUT(paramCtrl->entryForName(QStringLiteral("PID_ROLL_KP_MP"))->confirmedValue(), 42,
                              TestTimeout::mediumMs());
    QTRY_VERIFY_WITH_TIMEOUT(!paramCtrl->writeInProgress(), TestTimeout::mediumMs());
    QVERIFY(tuningCtrl->canUndo());

    QVERIFY(tuningCtrl->undoLastTune());
    QTRY_COMPARE_WITH_TIMEOUT(paramCtrl->entryForName(QStringLiteral("PID_ROLL_KP_MP"))->confirmedValue(), 10,
                              TestTimeout::mediumMs());
    QTRY_VERIFY_WITH_TIMEOUT(!paramCtrl->writeInProgress(), TestTimeout::mediumMs());

    tuningCtrl->onPageDeactivated();
    QTRY_VERIFY_WITH_TIMEOUT(!_mockLink->vegaAttitudeTargetStreamEnabled(), TestTimeout::mediumMs());

    // 5. MicroSD Onboard Logs (#117..#122)
    QVERIFY(!logCtrl->sdDetected());
    QVERIFY(logCtrl->refreshLogs());
    QTRY_VERIFY_WITH_TIMEOUT(!logCtrl->requestingList(), TestTimeout::mediumMs());
    QCOMPARE(logCtrl->logCount(), 0);

    _mockLink->setVegaSdStatus(1);
    _mockLink->emitVegaTelemetryBurst();
    QTRY_VERIFY_WITH_TIMEOUT(logCtrl->sdDetected(), TestTimeout::mediumMs());
    QVERIFY(logCtrl->refreshLogs());
    QTRY_VERIFY_WITH_TIMEOUT(!logCtrl->requestingList() && (logCtrl->logCount() == 1), TestTimeout::mediumMs());

    QTemporaryDir tempLogDir;
    QVERIFY(tempLogDir.isValid());
    QVERIFY(logCtrl->downloadLog(0, tempLogDir.path()));
    QTRY_VERIFY_WITH_TIMEOUT(!logCtrl->downloading() && !logCtrl->lastSavedPath().isEmpty(), TestTimeout::longMs());
    QFile downloadedLog(logCtrl->lastSavedPath());
    QVERIFY(downloadedLog.exists());
    QCOMPARE(downloadedLog.size(), 1000);

    QVERIFY(logCtrl->eraseAllLogs());
    QTRY_VERIFY_WITH_TIMEOUT(!logCtrl->requestingList() && (logCtrl->logCount() == 0), TestTimeout::mediumMs());

    // 6. VEGAFlasherController: VBL2 packing/verification, size guard, MicroSD export, Reboot (246 p1=3)
    VEGAFlasherController::Vbl2Metadata oversizedMeta;
    const QByteArray tooLarge(VEGAFlasherController::VBL2_MAX_PAYLOAD_BYTES + 1, 'X');
    QVERIFY(VEGAFlasherController::packVbl2(tooLarge, 0x00020000U, &oversizedMeta).isEmpty());
    QVERIFY(!oversizedMeta.valid);

    QTemporaryDir tempFlashDir;
    QVERIFY(tempFlashDir.isValid());
    const QString rawBinPath = tempFlashDir.filePath(QStringLiteral("test_app.bin"));
    {
        QFile rawFile(rawBinPath);
        QVERIFY(rawFile.open(QIODevice::WriteOnly));
        const QByteArray samplePayload(4096, 'V');
        QCOMPARE(rawFile.write(samplePayload), samplePayload.size());
    }
    QVERIFY(flasherCtrl->inspectFirmwareFile(rawBinPath));
    QVERIFY(flasherCtrl->imageValid());
    QVERIFY(!flasherCtrl->alreadyVbl2());
    QCOMPARE(flasherCtrl->payloadSizeBytes(), 4096);
    QVERIFY(!flasherCtrl->payloadCrc32Hex().isEmpty());
    QCOMPARE(flasherCtrl->payloadSha256Hex().size(), 64);

    const QString sdMountDir = tempFlashDir.filePath(QStringLiteral("sd_root"));
    QVERIFY(QDir().mkpath(sdMountDir));
    QVERIFY(flasherCtrl->stageToMicroSd(sdMountDir, true));
    const QString stagedFwPath = sdMountDir + QStringLiteral("/VEGA/FIRMWARE.BIN");
    QVERIFY(QFile::exists(stagedFwPath));
    QVERIFY(QFile::exists(sdMountDir + QStringLiteral("/VEGA/FLASH.REQ")));

    QFile stagedFile(stagedFwPath);
    QVERIFY(stagedFile.open(QIODevice::ReadOnly));
    const QByteArray stagedBytes = stagedFile.readAll();
    QCOMPARE(stagedBytes.size(), VEGAFlasherController::VBL2_HEADER_SIZE + 4096);
    VEGAFlasherController::Vbl2Metadata verifiedMeta;
    QVERIFY(VEGAFlasherController::verifyVbl2(stagedBytes, &verifiedMeta));
    QVERIFY(verifiedMeta.valid);
    QCOMPARE(verifiedMeta.length, 4096U);

    // Inspect already-VBL2-wrapped file cleanly
    QVERIFY(flasherCtrl->inspectFirmwareFile(stagedFwPath));
    QVERIFY(flasherCtrl->imageValid());
    QVERIFY(flasherCtrl->alreadyVbl2());

    // Reboot to Bootloader (246 p1=3)
    QVERIFY(flasherCtrl->canReboot());
    cmdSpy.clear();
    QVERIFY(flasherCtrl->rebootVehicle(true));
    QTRY_VERIFY_WITH_TIMEOUT(cmdSpy.count() >= 1, TestTimeout::mediumMs());
    QCOMPARE(cmdSpy.last().at(2).toInt(), static_cast<int>(MAV_CMD_PREFLIGHT_REBOOT_SHUTDOWN));
    QCOMPARE(cmdSpy.last().at(3).toInt(), static_cast<int>(MAV_RESULT_ACCEPTED));
    QCOMPARE(_mockLink->lastVegaRebootMode(), 3);
}

void VEGAPluginTest::_testFlightOpsSentinelAndFreshnessGuards()
{
    _connectMockLink(MAV_AUTOPILOT_GENERIC, MockConfiguration::FailNone, MockConfiguration::OptionVegaAries);
    QVERIFY(_vehicle);
    QVERIFY(waitForParametersReady());

    auto* const autoPilot = qobject_cast<VEGAAutoPilotPlugin*>(_vehicle->autopilotPlugin());
    QVERIFY(autoPilot != nullptr);
    VEGATelemetryModel* const telemetry = autoPilot->telemetry();
    QVERIFY(telemetry != nullptr);

    // Pause MockLink's periodic telemetry timer so injected sentinel/freshness frames are deterministic.
    _mockLink->setVegaTelemetrySuspended(true);

    const uint8_t sysId = static_cast<uint8_t>(_vehicle->id());
    const uint8_t compId = static_cast<uint8_t>(_vehicle->defaultComponentId());
    mavlink_message_t msg{};

    // 1. GPS_RAW_INT with INT32_MAX sentinels must NOT expose 214.74836° / 2147483 m MSL as valid
    mavlink_gps_raw_int_t gpsSentinel{};
    gpsSentinel.fix_type = GPS_FIX_TYPE_3D_FIX;
    gpsSentinel.lat = std::numeric_limits<int32_t>::max();
    gpsSentinel.lon = std::numeric_limits<int32_t>::max();
    gpsSentinel.alt = std::numeric_limits<int32_t>::max();
    gpsSentinel.eph = UINT16_MAX;
    gpsSentinel.vel = UINT16_MAX;
    gpsSentinel.cog = UINT16_MAX;
    gpsSentinel.satellites_visible = 8;
    mavlink_msg_gps_raw_int_encode(sysId, compId, &msg, &gpsSentinel);
    emit _vehicle->mavlinkMessageReceived(msg);
    QVERIFY(telemetry->gnssTelemetryValid());
    QVERIFY(telemetry->gnssFixValid());
    QVERIFY(std::isnan(telemetry->gnssLat()));
    QVERIFY(std::isnan(telemetry->gnssLon()));
    QVERIFY(!telemetry->absAltValid());
    QVERIFY(!telemetry->groundSpeedValid());

    // 2. GLOBAL_POSITION_INT with INT32_MAX sentinels must NOT mark relative/MSL altitude valid
    mavlink_global_position_int_t posSentinel{};
    posSentinel.relative_alt = std::numeric_limits<int32_t>::max();
    posSentinel.alt = std::numeric_limits<int32_t>::max();
    mavlink_msg_global_position_int_encode(sysId, compId, &msg, &posSentinel);
    emit _vehicle->mavlinkMessageReceived(msg);
    QVERIFY(!telemetry->relativeAltValid());
    QVERIFY(!telemetry->absAltValid());

    // 3. Valid ATTITUDE sets attitudeValid=true; NaN angle clears attitudeValid=false
    mavlink_attitude_t att{};
    att.roll = 0.1f;
    att.pitch = -0.05f;
    att.yaw = 0.2f;
    mavlink_msg_attitude_encode(sysId, compId, &msg, &att);
    emit _vehicle->mavlinkMessageReceived(msg);
    QVERIFY(telemetry->attitudeValid());

    att.roll = std::numeric_limits<float>::quiet_NaN();
    mavlink_msg_attitude_encode(sysId, compId, &msg, &att);
    emit _vehicle->mavlinkMessageReceived(msg);
    QVERIFY(!telemetry->attitudeValid());

    // 4. heartbeatFresh expires even while non-HEARTBEAT telemetry keeps streaming
    telemetry->setStaleTimeoutMs(180);
    mavlink_heartbeat_t hb{};
    hb.type = MAV_TYPE_QUADROTOR;
    hb.autopilot = MAV_AUTOPILOT_GENERIC;
    hb.base_mode = MAV_MODE_FLAG_CUSTOM_MODE_ENABLED;
    hb.system_status = MAV_STATE_STANDBY;
    mavlink_msg_heartbeat_encode(sysId, compId, &msg, &hb);
    emit _vehicle->mavlinkMessageReceived(msg);
    QVERIFY(telemetry->heartbeatFresh());

    QElapsedTimer waitTimer;
    waitTimer.start();
    mavlink_sys_status_t sys{};
    sys.voltage_battery = UINT16_MAX;
    sys.current_battery = -1;
    sys.battery_remaining = -1;
    mavlink_msg_sys_status_encode(sysId, compId, &msg, &sys);
    QTRY_VERIFY_WITH_TIMEOUT(([&]() {
                                 emit _vehicle->mavlinkMessageReceived(msg);
                                 telemetry->evaluateStaleness();
                                 return !telemetry->heartbeatFresh();
                             })(),
                             1500);
    QVERIFY(!telemetry->telemetryStale());
    QVERIFY(!telemetry->heartbeatFresh());

    // 5. SYS_STATUS clearing baro health invalidates relativeAltValid and blocks stale GLOBAL_POSITION_INT AGL
    telemetry->setStaleTimeoutMs(3500);
    mavlink_sys_status_t baroOk{};
    baroOk.onboard_control_sensors_present = MAV_SYS_STATUS_SENSOR_ABSOLUTE_PRESSURE;
    baroOk.onboard_control_sensors_enabled = MAV_SYS_STATUS_SENSOR_ABSOLUTE_PRESSURE;
    baroOk.onboard_control_sensors_health = MAV_SYS_STATUS_SENSOR_ABSOLUTE_PRESSURE;
    baroOk.voltage_battery = UINT16_MAX;
    baroOk.current_battery = -1;
    baroOk.battery_remaining = -1;
    mavlink_msg_sys_status_encode(sysId, compId, &msg, &baroOk);
    emit _vehicle->mavlinkMessageReceived(msg);
    QVERIFY(telemetry->baroHealthy());

    mavlink_global_position_int_t validRel{};
    validRel.relative_alt = 1230;
    validRel.alt = std::numeric_limits<int32_t>::max();
    mavlink_msg_global_position_int_encode(sysId, compId, &msg, &validRel);
    emit _vehicle->mavlinkMessageReceived(msg);
    QVERIFY(telemetry->relativeAltValid());

    mavlink_sys_status_t baroFail = baroOk;
    baroFail.onboard_control_sensors_health = 0U;
    mavlink_msg_sys_status_encode(sysId, compId, &msg, &baroFail);
    emit _vehicle->mavlinkMessageReceived(msg);
    QVERIFY(!telemetry->baroHealthy());
    QVERIFY(!telemetry->baroTelemetryValid());
    QVERIFY(!telemetry->pressureAltitudeValid());
    QVERIFY(!telemetry->relativeAltValid());

    mavlink_msg_global_position_int_encode(sysId, compId, &msg, &validRel);
    emit _vehicle->mavlinkMessageReceived(msg);
    QVERIFY(!telemetry->relativeAltValid());

    // 6. VFR_HUD NaN airspeed clears previously valid airspeedValid flag
    mavlink_vfr_hud_t hud{};
    hud.airspeed = 12.5f;
    mavlink_msg_vfr_hud_encode(sysId, compId, &msg, &hud);
    emit _vehicle->mavlinkMessageReceived(msg);
    QVERIFY(telemetry->airspeedValid());

    hud.airspeed = std::numeric_limits<float>::quiet_NaN();
    mavlink_msg_vfr_hud_encode(sysId, compId, &msg, &hud);
    emit _vehicle->mavlinkMessageReceived(msg);
    QVERIFY(!telemetry->airspeedValid());
}

void VEGAPluginTest::_testSummaryTelemetryAndPrearmGuards()
{
    _connectMockLink(MAV_AUTOPILOT_GENERIC, MockConfiguration::FailNone, MockConfiguration::OptionVegaAries);
    QVERIFY(_vehicle);
    QVERIFY(waitForParametersReady());

    auto* const autoPilot = qobject_cast<VEGAAutoPilotPlugin*>(_vehicle->autopilotPlugin());
    QVERIFY(autoPilot != nullptr);
    VEGATelemetryModel* const telemetry = autoPilot->telemetry();
    QVERIFY(telemetry != nullptr);
    _mockLink->setVegaTelemetrySuspended(true);

    const uint8_t sysId = static_cast<uint8_t>(_vehicle->id());
    const uint8_t compId = static_cast<uint8_t>(_vehicle->defaultComponentId());
    const auto sendNvf = [&](const char* name, float value) {
        mavlink_message_t msg{};
        mavlink_named_value_float_t nvf{};
        std::memcpy(nvf.name, name, std::min(std::strlen(name), sizeof(nvf.name)));
        nvf.value = value;
        mavlink_msg_named_value_float_encode(sysId, compId, &msg, &nvf);
        emit _vehicle->mavlinkMessageReceived(msg);
    };
    const auto sendNvi = [&](const char* name, int32_t value) {
        mavlink_message_t msg{};
        mavlink_named_value_int_t nvi{};
        std::memcpy(nvi.name, name, std::min(std::strlen(name), sizeof(nvi.name)));
        nvi.value = value;
        mavlink_msg_named_value_int_encode(sysId, compId, &msg, &nvi);
        emit _vehicle->mavlinkMessageReceived(msg);
    };

    // 1. RX_OVF and RX_ERR accept non-negative integers and reject invalid values
    sendNvf("RX_ERR", 3.0f);
    sendNvf("RX_OVF", 2.0f);
    QCOMPARE(telemetry->rxErrors(), 3);
    QCOMPARE(telemetry->rxOverflow(), 2);

    sendNvf("RX_ERR", -1.0f);
    sendNvf("RX_OVF", 1.5f);
    sendNvf("RX_OVF", std::numeric_limits<float>::quiet_NaN());
    QCOMPARE(telemetry->rxErrors(), 3);
    QCOMPARE(telemetry->rxOverflow(), 2);

    // 2. Unknown pre-arm bit (bit 15) decodes cleanly with Warning severity and guidance
    sendNvi("PREARM_MSK", static_cast<int32_t>(1U << 15));
    QVERIFY(telemetry->prearmMaskValid());
    QCOMPARE(telemetry->prearmBlockers().size(), 1);
    const QVariantMap bit15 = telemetry->prearmBlockers().first().toMap();
    QCOMPARE(bit15.value(QStringLiteral("bit")).toInt(), 15);
    QCOMPARE(bit15.value(QStringLiteral("key")).toString(), QStringLiteral("BIT_15"));
    QCOMPARE(bit15.value(QStringLiteral("severity")).toString(), QStringLiteral("Warning"));
    QCOMPARE(bit15.value(QStringLiteral("sectionId")).toString(), QStringLiteral("intelligence"));

    // 3. SD_STATUS valid then invalidated on stale timeout
    sendNvi("SD_STATUS", 1);
    QVERIFY(telemetry->sdStatusValid());
    QCOMPARE(telemetry->sdStatusLabel(), QStringLiteral("Ready"));

    telemetry->setStaleTimeoutMs(180);
    QTRY_VERIFY_WITH_TIMEOUT(([&]() {
                                 telemetry->evaluateStaleness();
                                 return telemetry->telemetryStale();
                             })(),
                             1500);
    QVERIFY(!telemetry->sdStatusValid());
    QVERIFY(!telemetry->prearmMaskValid());
    QCOMPARE(telemetry->rxErrors(), -1);
    QCOMPARE(telemetry->rxOverflow(), -1);

    // 4. Heartbeat loss and recovery while SYS_STATUS keeps link alive
    mavlink_message_t msg{};
    mavlink_heartbeat_t hb{};
    hb.type = MAV_TYPE_QUADROTOR;
    hb.autopilot = MAV_AUTOPILOT_GENERIC;
    hb.base_mode = MAV_MODE_FLAG_CUSTOM_MODE_ENABLED;
    hb.system_status = MAV_STATE_STANDBY;
    mavlink_msg_heartbeat_encode(sysId, compId, &msg, &hb);
    emit _vehicle->mavlinkMessageReceived(msg);
    QVERIFY(telemetry->heartbeatFresh());

    mavlink_sys_status_t sys{};
    sys.voltage_battery = UINT16_MAX;
    sys.current_battery = -1;
    sys.battery_remaining = -1;
    mavlink_msg_sys_status_encode(sysId, compId, &msg, &sys);
    QTRY_VERIFY_WITH_TIMEOUT(([&]() {
                                 emit _vehicle->mavlinkMessageReceived(msg);
                                 telemetry->evaluateStaleness();
                                 return !telemetry->heartbeatFresh();
                             })(),
                             1500);
    QVERIFY(!telemetry->telemetryStale());

    mavlink_msg_heartbeat_encode(sysId, compId, &msg, &hb);
    emit _vehicle->mavlinkMessageReceived(msg);
    QVERIFY(telemetry->heartbeatFresh());
}
