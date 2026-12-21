#include "LogViewerVEGAVLogParser.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>

#include <QtCore/QCoreApplication>
#include <QtCore/QFile>
#include <QtCore/QPointF>
#include <QtCore/QStringList>
#include <QtCore/QVariantMap>

namespace {

constexpr uint32_t kVLogMagic = 0x474F4C56U;       // "VLOG" LE
constexpr uint16_t kVLogBoardAriesV3 = 0x4133U;    // "A3" LE
constexpr qint64 kVLogHeaderSize = 32;
constexpr qint64 kVLogRecSizeV1 = 64;
constexpr qint64 kVLogRecSizeV2 = 128;

constexpr uint8_t kVLogErrRcLost = 1U << 0;
constexpr uint8_t kVLogErrFailsafe = 1U << 1;
constexpr uint8_t kVLogErrSensorFault = 1U << 2;
constexpr uint8_t kVLogErrGcsLost = 1U << 3;
constexpr uint8_t kVLogErrSdErr = 1U << 4;
constexpr uint8_t kVLogErrWdtReset = 1U << 5;
constexpr uint8_t kVLogErrUartErr = 1U << 6;
constexpr uint8_t kVLogErrI2CRecov = 1U << 7;

constexpr uint8_t kVLogDiagCanaryIntact = 1U << 0;
constexpr uint8_t kVLogDiagStackCreep = 1U << 1;
constexpr uint8_t kVLogDiagHealthValid = 1U << 2;

constexpr uint32_t kVLogReasonPwrWarn = 1U << 10;
constexpr uint32_t kVLogReasonPwrCrit = 1U << 11;
constexpr uint32_t kVLogReasonPwrUnstable = 1U << 12;

uint16_t vlogRdU16(const uchar *p)
{
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

int16_t vlogRdI16(const uchar *p)
{
    return static_cast<int16_t>(vlogRdU16(p));
}

uint32_t vlogRdU32(const uchar *p)
{
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

int32_t vlogRdI32(const uchar *p)
{
    return static_cast<int32_t>(vlogRdU32(p));
}

QString vlogModeName(uint8_t mode)
{
    switch (mode) {
    case 0: return QStringLiteral("Stabilize");
    case 1: return QStringLiteral("Alt Hold");
    case 2: return QStringLiteral("Loiter");
    case 3: return QStringLiteral("RTL");
    case 4: return QStringLiteral("Land");
    case 5: return QStringLiteral("Takeoff");
    case 6: return QStringLiteral("Manual");
    case 7: return QStringLiteral("Guided");
    case 8: return QStringLiteral("Auto");
    default: return QStringLiteral("Unknown %1").arg(mode);
    }
}

QStringList vlogDecodeErrFlags(uint8_t mask)
{
    QStringList out;
    if (mask & kVLogErrRcLost)      { out.append(QStringLiteral("RC_LOST")); }
    if (mask & kVLogErrFailsafe)    { out.append(QStringLiteral("FAILSAFE")); }
    if (mask & kVLogErrSensorFault) { out.append(QStringLiteral("SENSOR_FAULT")); }
    if (mask & kVLogErrGcsLost)     { out.append(QStringLiteral("GCS_LOST")); }
    if (mask & kVLogErrSdErr)       { out.append(QStringLiteral("SD_ERR")); }
    if (mask & kVLogErrWdtReset)    { out.append(QStringLiteral("WDT_RESET")); }
    if (mask & kVLogErrUartErr)     { out.append(QStringLiteral("UART_ERR")); }
    if (mask & kVLogErrI2CRecov)    { out.append(QStringLiteral("I2C_RECOV")); }
    return out;
}

void vlogAppendEvent(QVariantList &events, double timeSec, const QString &type, const QString &description)
{
    if (timeSec < 0.0 || description.isEmpty()) {
        return;
    }
    QVariantMap row;
    row.insert(QStringLiteral("time"), timeSec);
    row.insert(QStringLiteral("type"), type);
    row.insert(QStringLiteral("description"), description);
    events.append(row);
}

void vlogAppendMessage(QVariantList &messages, double timeSec, const QString &text)
{
    if (text.isEmpty()) {
        return;
    }
    QVariantMap row;
    row.insert(QStringLiteral("time"), timeSec);
    row.insert(QStringLiteral("text"), text);
    messages.append(row);
}

void vlogAddSample(LogParseResult &result, const QString &field, double tSec, double value)
{
    result.fieldSamples[field].append(QPointF(tSec, value));
}

} // namespace

namespace VEGAVLogParser {

bool isVLogFile(const QString &filePath)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    uchar magicBytes[4] = {};
    if (file.read(reinterpret_cast<char *>(magicBytes), 4) != 4) {
        return false;
    }
    return vlogRdU32(magicBytes) == kVLogMagic;
}

LogParseResult parseFile(const QString &filePath,
                         const ProgressCallback &progressCallback,
                         const CancelToken &cancelToken)
{
    LogParseResult result;
    result.sourceType = LogParseResult::SourceType::VEGAVLog;
    result.detectedVehicleType = QStringLiteral("VEGA ARIES v3.0");

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        result.errorMessage = QCoreApplication::translate("LogFileParser", "Failed to open file");
        return result;
    }

    const qint64 fileSize = file.size();
    if (fileSize < kVLogHeaderSize) {
        result.errorMessage = QCoreApplication::translate(
            "LogFileParser", "File too short for VLOG header (%1 bytes)").arg(fileSize);
        return result;
    }
    if (fileSize > std::numeric_limits<qsizetype>::max()) {
        result.errorMessage = QCoreApplication::translate("LogFileParser", "File is too large to parse");
        return result;
    }

    const QByteArray bytes = file.readAll();
    file.close();
    if (bytes.size() < kVLogHeaderSize) {
        result.errorMessage = QCoreApplication::translate("LogFileParser", "Failed to read VLOG header");
        return result;
    }

    const auto *raw = reinterpret_cast<const uchar *>(bytes.constData());
    const uint32_t magic = vlogRdU32(raw + 0);
    const uint16_t version = vlogRdU16(raw + 4);
    const uint16_t recSize = vlogRdU16(raw + 6);
    const uint32_t fwVer = vlogRdU32(raw + 8);
    const uint32_t bootMs = vlogRdU32(raw + 12);
    const uint16_t boardId = vlogRdU16(raw + 16);

    if (magic != kVLogMagic) {
        result.errorMessage = QCoreApplication::translate("LogFileParser", "Invalid VLOG magic header");
        return result;
    }
    if (boardId != kVLogBoardAriesV3) {
        result.errorMessage = QCoreApplication::translate(
            "LogFileParser", "Unsupported VLOG board ID: 0x%1").arg(boardId, 4, 16, QLatin1Char('0'));
        return result;
    }
    if (!((version == 1 && recSize == kVLogRecSizeV1) || (version == 2 && recSize == kVLogRecSizeV2))) {
        result.errorMessage = QCoreApplication::translate(
            "LogFileParser", "Invalid VLOG version/record size: v%1 / %2 B").arg(version).arg(recSize);
        return result;
    }

    result.firmwareMajorVersion = static_cast<int>((fwVer >> 16) & 0xFFU);
    result.firmwareMinorVersion = static_cast<int>((fwVer >> 8) & 0xFFU);

    const qint64 payloadSize = bytes.size() - kVLogHeaderSize;
    const qint64 recordCount = payloadSize / recSize;
    const qint64 truncatedTail = payloadSize % recSize;

    vlogAppendMessage(result.messages, 0.0,
        QCoreApplication::translate("LogFileParser",
            "VEGA VLOG v%1 (%2 B/rec), FW 0x%3, Board 0x%4, Boot %5 ms, %6 record(s)")
            .arg(version)
            .arg(recSize)
            .arg(fwVer, 8, 16, QLatin1Char('0'))
            .arg(boardId, 4, 16, QLatin1Char('0'))
            .arg(bootMs)
            .arg(recordCount));

    if (truncatedTail > 0) {
        vlogAppendMessage(result.messages, 0.0,
            QCoreApplication::translate("LogFileParser",
                "Warning: truncated trailing partial record (%1 bytes ignored)").arg(truncatedTail));
    }

    QStringList fields = {
        QStringLiteral("ATT.Roll"), QStringLiteral("ATT.Pitch"), QStringLiteral("ATT.Yaw"),
        QStringLiteral("GYR.X"), QStringLiteral("GYR.Y"), QStringLiteral("GYR.Z"),
        QStringLiteral("ACC.X"), QStringLiteral("ACC.Y"), QStringLiteral("ACC.Z"),
        QStringLiteral("BARO.Alt"), QStringLiteral("BARO.Press"),
        QStringLiteral("GPS.Lat"), QStringLiteral("GPS.Lon"), QStringLiteral("GPS.Alt"),
        QStringLiteral("GPS.Fix"), QStringLiteral("GPS.Sats"),
        QStringLiteral("BATT.Volt"),
        QStringLiteral("RC.C1"), QStringLiteral("RC.C2"), QStringLiteral("RC.C3"), QStringLiteral("RC.C4"),
        QStringLiteral("PWM.C1"), QStringLiteral("PWM.C2"), QStringLiteral("PWM.C3"), QStringLiteral("PWM.C4"),
        QStringLiteral("SYS.Mode"), QStringLiteral("SYS.Armed"), QStringLiteral("SYS.Health"),
        QStringLiteral("SYS.ErrFlags")
    };
    if (version == 2) {
        fields.append({
            QStringLiteral("DIAG.CpuPct"), QStringLiteral("DIAG.CpuPeakPct"),
            QStringLiteral("DIAG.RamPct"), QStringLiteral("DIAG.RamGapB"),
            QStringLiteral("DIAG.StackPeakB"), QStringLiteral("DIAG.StackHeadroomB"),
            QStringLiteral("DIAG.StackPct"), QStringLiteral("DIAG.LoopHz"),
            QStringLiteral("DIAG.LoopOverruns"), QStringLiteral("DIAG.WorstTaskUs"),
            QStringLiteral("DIAG.UartRxOvr"), QStringLiteral("DIAG.UartRxErr"),
            QStringLiteral("DIAG.UartTxDrops"), QStringLiteral("DIAG.SpiSdErr"),
            QStringLiteral("DIAG.I2CRecov"), QStringLiteral("DIAG.SdFlushErr"),
            QStringLiteral("DIAG.SdDropRec"), QStringLiteral("DIAG.Seq")
        });
    }

    for (const QString &f : fields) {
        result.fieldSamples[f].reserve(static_cast<qsizetype>(recordCount));
    }

    bool havePrevTs = false;
    uint32_t prevTsMs = 0;
    double unwrappedMs = 0.0;
    double firstTimeSec = 0.0;
    double lastTimeSec = 0.0;

    bool havePrevSeq = false;
    uint32_t prevSeq = 0;
    uint64_t missingRecords = 0;

    bool hasOpenMode = false;
    uint8_t currentMode = 0;
    QString currentModeName;
    double modeStartSec = 0.0;

    bool havePrevArmed = false;
    bool prevArmed = false;
    uint8_t prevErrFlags = 0;
    uint32_t prevReasons = 0;
    bool canaryAlerted = false;
    bool creepAlerted = false;

    const qint64 progressStep = std::max<qint64>(1, recordCount / 100);

    for (qint64 i = 0; i < recordCount; ++i) {
        if (cancelToken && cancelToken->load(std::memory_order_relaxed)) {
            return result;
        }
        if (progressCallback && ((i % progressStep) == 0)) {
            progressCallback(static_cast<float>(i) / static_cast<float>(recordCount));
        }

        const uchar *rec = raw + kVLogHeaderSize + i * recSize;
        const uint32_t tsMs = vlogRdU32(rec + 0);

        if (!havePrevTs) {
            unwrappedMs = static_cast<double>(tsMs);
            firstTimeSec = unwrappedMs / 1000.0;
            havePrevTs = true;
        } else if (tsMs >= prevTsMs) {
            unwrappedMs += static_cast<double>(tsMs - prevTsMs);
        } else {
            const uint32_t deltaU32 = tsMs - prevTsMs;
            if (deltaU32 < 0x80000000U) {
                unwrappedMs += static_cast<double>(deltaU32);
                const double tWarn = unwrappedMs / 1000.0;
                vlogAppendMessage(result.messages, tWarn,
                    QCoreApplication::translate("LogFileParser",
                        "Warning: timestamp rollover (%1 -> %2 ms)").arg(prevTsMs).arg(tsMs));
                vlogAppendEvent(result.events, tWarn, QStringLiteral("TIME"),
                    QCoreApplication::translate("LogFileParser", "Timestamp rollover"));
            } else {
                vlogAppendMessage(result.messages, unwrappedMs / 1000.0,
                    QCoreApplication::translate("LogFileParser",
                        "Warning: timestamp moved backwards (%1 -> %2 ms)").arg(prevTsMs).arg(tsMs));
            }
        }
        prevTsMs = tsMs;
        const double tSec = unwrappedMs / 1000.0;
        lastTimeSec = tSec;

        const double rollDeg = vlogRdI16(rec + 4) / 100.0;
        const double pitchDeg = vlogRdI16(rec + 6) / 100.0;
        const double yawDeg = vlogRdU16(rec + 8) / 100.0;
        const double gyroX = vlogRdI16(rec + 10) / 10.0;
        const double gyroY = vlogRdI16(rec + 12) / 10.0;
        const double gyroZ = vlogRdI16(rec + 14) / 10.0;
        const int16_t accX = vlogRdI16(rec + 16);
        const int16_t accY = vlogRdI16(rec + 18);
        const int16_t accZ = vlogRdI16(rec + 20);
        const double baroAltM = vlogRdI32(rec + 22) / 1000.0;
        const uint32_t baroPressPa = vlogRdU32(rec + 26);
        const double gnssLat = vlogRdI32(rec + 30) / 1.0e7;
        const double gnssLon = vlogRdI32(rec + 34) / 1.0e7;
        const double gnssAltM = vlogRdI32(rec + 38) / 1000.0;
        const double battV = vlogRdU16(rec + 42) / 1000.0;
        const uint8_t flightMode = rec[60];
        const uint8_t sysHealth = rec[61];
        const bool armed = (sysHealth & 0x80U) != 0U;
        const uint8_t healthState = sysHealth & 0x7FU;
        const uint8_t gnssFix = rec[62] & 0x0FU;
        const uint8_t gnssSats = (rec[62] >> 4) & 0x0FU;
        const uint8_t errFlags = rec[63];

        vlogAddSample(result, QStringLiteral("ATT.Roll"), tSec, rollDeg);
        vlogAddSample(result, QStringLiteral("ATT.Pitch"), tSec, pitchDeg);
        vlogAddSample(result, QStringLiteral("ATT.Yaw"), tSec, yawDeg);
        vlogAddSample(result, QStringLiteral("GYR.X"), tSec, gyroX);
        vlogAddSample(result, QStringLiteral("GYR.Y"), tSec, gyroY);
        vlogAddSample(result, QStringLiteral("GYR.Z"), tSec, gyroZ);
        vlogAddSample(result, QStringLiteral("ACC.X"), tSec, accX);
        vlogAddSample(result, QStringLiteral("ACC.Y"), tSec, accY);
        vlogAddSample(result, QStringLiteral("ACC.Z"), tSec, accZ);
        vlogAddSample(result, QStringLiteral("BARO.Alt"), tSec, baroAltM);
        vlogAddSample(result, QStringLiteral("BARO.Press"), tSec, baroPressPa);
        vlogAddSample(result, QStringLiteral("GPS.Lat"), tSec, gnssLat);
        vlogAddSample(result, QStringLiteral("GPS.Lon"), tSec, gnssLon);
        vlogAddSample(result, QStringLiteral("GPS.Alt"), tSec, gnssAltM);
        vlogAddSample(result, QStringLiteral("GPS.Fix"), tSec, gnssFix);
        vlogAddSample(result, QStringLiteral("GPS.Sats"), tSec, gnssSats);
        vlogAddSample(result, QStringLiteral("BATT.Volt"), tSec, battV);
        vlogAddSample(result, QStringLiteral("RC.C1"), tSec, vlogRdU16(rec + 44));
        vlogAddSample(result, QStringLiteral("RC.C2"), tSec, vlogRdU16(rec + 46));
        vlogAddSample(result, QStringLiteral("RC.C3"), tSec, vlogRdU16(rec + 48));
        vlogAddSample(result, QStringLiteral("RC.C4"), tSec, vlogRdU16(rec + 50));
        vlogAddSample(result, QStringLiteral("PWM.C1"), tSec, vlogRdU16(rec + 52));
        vlogAddSample(result, QStringLiteral("PWM.C2"), tSec, vlogRdU16(rec + 54));
        vlogAddSample(result, QStringLiteral("PWM.C3"), tSec, vlogRdU16(rec + 56));
        vlogAddSample(result, QStringLiteral("PWM.C4"), tSec, vlogRdU16(rec + 58));
        vlogAddSample(result, QStringLiteral("SYS.Mode"), tSec, flightMode);
        vlogAddSample(result, QStringLiteral("SYS.Armed"), tSec, armed ? 1.0 : 0.0);
        vlogAddSample(result, QStringLiteral("SYS.Health"), tSec, healthState);
        vlogAddSample(result, QStringLiteral("SYS.ErrFlags"), tSec, errFlags);

        if (!hasOpenMode || flightMode != currentMode) {
            if (hasOpenMode && tSec > modeStartSec) {
                QVariantMap seg;
                seg.insert(QStringLiteral("mode"), currentModeName);
                seg.insert(QStringLiteral("start"), modeStartSec);
                seg.insert(QStringLiteral("end"), tSec);
                result.modeSegments.append(seg);
            }
            currentMode = flightMode;
            currentModeName = vlogModeName(flightMode);
            modeStartSec = tSec;
            hasOpenMode = true;
            vlogAppendEvent(result.events, tSec, QStringLiteral("MODE"),
                QCoreApplication::translate("LogFileParser", "Mode: %1").arg(currentModeName));
        }

        if (havePrevArmed && armed != prevArmed) {
            vlogAppendEvent(result.events, tSec, QStringLiteral("ARM"),
                armed ? QCoreApplication::translate("LogFileParser", "Armed")
                      : QCoreApplication::translate("LogFileParser", "Disarmed"));
        }
        prevArmed = armed;
        havePrevArmed = true;

        const uint8_t newErr = static_cast<uint8_t>(errFlags & ~prevErrFlags);
        const uint8_t clrErr = static_cast<uint8_t>(prevErrFlags & ~errFlags);
        if (newErr != 0U) {
            const QString names = vlogDecodeErrFlags(newErr).join(QStringLiteral(", "));
            vlogAppendEvent(result.events, tSec, QStringLiteral("FAILSAFE"),
                QCoreApplication::translate("LogFileParser", "Fault set: %1").arg(names));
            vlogAppendMessage(result.messages, tSec,
                QCoreApplication::translate("LogFileParser", "Fault set: %1").arg(names));
        }
        if (clrErr != 0U) {
            const QString names = vlogDecodeErrFlags(clrErr).join(QStringLiteral(", "));
            vlogAppendEvent(result.events, tSec, QStringLiteral("RECOVER"),
                QCoreApplication::translate("LogFileParser", "Fault cleared: %1").arg(names));
        }
        prevErrFlags = errFlags;

        if (version == 2) {
            const uchar *ext = rec + kVLogRecSizeV1;
            const uint32_t reasons = vlogRdU32(ext + 32);
            const uint8_t diagFlags = ext[37];
            const uint32_t seq = vlogRdU32(ext + 52);

            vlogAddSample(result, QStringLiteral("DIAG.CpuPct"), tSec, vlogRdU16(ext + 0) / 10.0);
            vlogAddSample(result, QStringLiteral("DIAG.CpuPeakPct"), tSec, vlogRdU16(ext + 2) / 10.0);
            vlogAddSample(result, QStringLiteral("DIAG.RamPct"), tSec, vlogRdU16(ext + 4) / 10.0);
            vlogAddSample(result, QStringLiteral("DIAG.RamGapB"), tSec, vlogRdU32(ext + 6));
            vlogAddSample(result, QStringLiteral("DIAG.StackPeakB"), tSec, vlogRdU16(ext + 10));
            vlogAddSample(result, QStringLiteral("DIAG.StackHeadroomB"), tSec, vlogRdU16(ext + 12));
            vlogAddSample(result, QStringLiteral("DIAG.StackPct"), tSec, vlogRdU16(ext + 14) / 10.0);
            vlogAddSample(result, QStringLiteral("DIAG.LoopHz"), tSec, vlogRdU16(ext + 16) / 10.0);
            vlogAddSample(result, QStringLiteral("DIAG.LoopOverruns"), tSec, vlogRdU16(ext + 18));
            vlogAddSample(result, QStringLiteral("DIAG.WorstTaskUs"), tSec, vlogRdU32(ext + 20));
            vlogAddSample(result, QStringLiteral("DIAG.UartRxOvr"), tSec, vlogRdU16(ext + 24));
            vlogAddSample(result, QStringLiteral("DIAG.UartRxErr"), tSec, vlogRdU16(ext + 26));
            vlogAddSample(result, QStringLiteral("DIAG.UartTxDrops"), tSec, vlogRdU16(ext + 28));
            vlogAddSample(result, QStringLiteral("DIAG.SpiSdErr"), tSec, vlogRdU16(ext + 30));
            vlogAddSample(result, QStringLiteral("DIAG.I2CRecov"), tSec, vlogRdU16(ext + 38));
            vlogAddSample(result, QStringLiteral("DIAG.SdFlushErr"), tSec, vlogRdU32(ext + 40));
            vlogAddSample(result, QStringLiteral("DIAG.SdDropRec"), tSec, vlogRdU32(ext + 44));
            vlogAddSample(result, QStringLiteral("DIAG.Seq"), tSec, seq);

            if (havePrevSeq && seq > prevSeq + 1U) {
                const uint32_t gap = seq - prevSeq - 1U;
                missingRecords += gap;
                vlogAppendMessage(result.messages, tSec,
                    QCoreApplication::translate("LogFileParser",
                        "Warning: missing %1 record(s) between seq %2 and %3").arg(gap).arg(prevSeq).arg(seq));
                QVariantMap dropout;
                dropout.insert(QStringLiteral("start"), modeStartSec > tSec ? tSec : std::max(firstTimeSec, tSec - 0.05));
                dropout.insert(QStringLiteral("duration"), gap * 0.05);
                result.dropouts.append(dropout);
            } else if (havePrevSeq && seq <= prevSeq) {
                vlogAppendMessage(result.messages, tSec,
                    QCoreApplication::translate("LogFileParser",
                        "Warning: non-monotonic sequence (%1 -> %2)").arg(prevSeq).arg(seq));
            }
            prevSeq = seq;
            havePrevSeq = true;

            const uint32_t newPwr = (reasons & ~prevReasons) &
                                    (kVLogReasonPwrWarn | kVLogReasonPwrCrit | kVLogReasonPwrUnstable);
            if (newPwr != 0U) {
                QStringList pwr;
                if (newPwr & kVLogReasonPwrWarn)     { pwr.append(QStringLiteral("PWR_WARN")); }
                if (newPwr & kVLogReasonPwrCrit)     { pwr.append(QStringLiteral("PWR_CRIT")); }
                if (newPwr & kVLogReasonPwrUnstable) { pwr.append(QStringLiteral("PWR_UNSTABLE")); }
                vlogAppendEvent(result.events, tSec, QStringLiteral("POWER"),
                    QCoreApplication::translate("LogFileParser", "Battery alert: %1").arg(pwr.join(QStringLiteral(", "))));
            }
            prevReasons = reasons;

            if (!canaryAlerted && (diagFlags & kVLogDiagHealthValid) && !(diagFlags & kVLogDiagCanaryIntact)) {
                canaryAlerted = true;
                vlogAppendEvent(result.events, tSec, QStringLiteral("HEALTH"),
                    QCoreApplication::translate("LogFileParser", "Stack canary corrupted"));
            }
            if (!creepAlerted && (diagFlags & kVLogDiagStackCreep)) {
                creepAlerted = true;
                vlogAppendEvent(result.events, tSec, QStringLiteral("HEALTH"),
                    QCoreApplication::translate("LogFileParser", "Stack creep detected"));
            }
        }
    }

    if (hasOpenMode && lastTimeSec >= modeStartSec) {
        QVariantMap seg;
        seg.insert(QStringLiteral("mode"), currentModeName);
        seg.insert(QStringLiteral("start"), modeStartSec);
        seg.insert(QStringLiteral("end"), lastTimeSec);
        result.modeSegments.append(seg);
    }

    if (missingRecords > 0) {
        vlogAppendMessage(result.messages, lastTimeSec,
            QCoreApplication::translate("LogFileParser",
                "Integrity summary: %1 missing record(s) detected").arg(missingRecords));
    }

    result.availableFields = fields;
    std::sort(result.availableFields.begin(), result.availableFields.end());
    result.plottableFields = result.availableFields;
    result.sampleCount = static_cast<int>(recordCount);
    if (recordCount > 0) {
        result.minTimestamp = firstTimeSec;
        result.maxTimestamp = lastTimeSec;
    }
    result.ok = true;
    return result;
}

} // namespace VEGAVLogParser
