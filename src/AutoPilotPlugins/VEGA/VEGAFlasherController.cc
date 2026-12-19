#include "VEGAFlasherController.h"

#include <cstring>

#include <QtCore/QCryptographicHash>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QProcess>
#include <QtCore/QSaveFile>
#include <QtCore/QUrl>
#include <QtCore/QtEndian>

#include "LinkInterface.h"
#include "LinkManager.h"
#include "MAVLinkLib.h"
#include "MultiVehicleManager.h"
#include "QGCLoggingCategory.h"
#include "VEGATelemetryModel.h"
#include "Vehicle.h"
#include "VehicleLinkManager.h"

QGC_LOGGING_CATEGORY(VEGAFlasherControllerLog, "AutoPilotPlugins.VEGA.VEGAFlasherController")

namespace {
quint32 readU32Le(const uchar* p)
{
    return qFromLittleEndian<quint32>(p);
}

quint16 readU16Le(const uchar* p)
{
    return qFromLittleEndian<quint16>(p);
}

void writeU32Le(uchar* p, quint32 v)
{
    qToLittleEndian<quint32>(v, p);
}

void writeU16Le(uchar* p, quint16 v)
{
    qToLittleEndian<quint16>(v, p);
}

QString formatHex32(quint32 val)
{
    return QStringLiteral("0x%1").arg(val, 8, 16, QLatin1Char('0')).toUpper();
}
}  // namespace

VEGAFlasherController::VEGAFlasherController(Vehicle* vehicle, VEGATelemetryModel* telemetry, QObject* parent)
    : QObject(parent)
    , _vehicle(vehicle)
    , _telemetry(telemetry)
{
    if (_vehicle) {
        connect(_vehicle, &Vehicle::armedChanged, this, &VEGAFlasherController::_onArmedChanged);
    }
    if (_telemetry) {
        connect(_telemetry, &VEGATelemetryModel::telemetryChanged, this, &VEGAFlasherController::_onTelemetryChanged);
    }

#if QT_CONFIG(process)
    _process = new QProcess(this);
    _process->setProcessChannelMode(QProcess::MergedChannels);
    connect(_process, &QProcess::readyReadStandardOutput, this, &VEGAFlasherController::_onProcessReadyRead);
    connect(_process, &QProcess::finished, this, &VEGAFlasherController::_onProcessFinished);
    connect(_process, &QProcess::errorOccurred, this, &VEGAFlasherController::_onProcessError);
#endif
}

VEGAFlasherController::~VEGAFlasherController()
{
#if QT_CONFIG(process)
    if (_process && (_process->state() != QProcess::NotRunning)) {
        _process->kill();
        _process->waitForFinished(1000);
    }
#endif
    if (_linkPausedForFlash) {
        LinkManager::instance()->setConnectionsAllowed();
    }
}

quint32 VEGAFlasherController::computeCrc32(const QByteArray& data)
{
    quint32 crc = 0xFFFFFFFFU;
    for (const unsigned char byte : data) {
        crc ^= byte;
        for (int bit = 0; bit < 8; ++bit) {
            crc = ((crc & 1U) != 0U) ? ((crc >> 1) ^ 0xEDB88320U) : (crc >> 1);
        }
    }
    return crc ^ 0xFFFFFFFFU;
}

QByteArray VEGAFlasherController::packVbl2(const QByteArray& rawPayload, quint32 fwVersion, Vbl2Metadata* outMeta)
{
    Vbl2Metadata meta;
    if (rawPayload.isEmpty()) {
        meta.error = tr("Firmware binary is empty.");
        if (outMeta) {
            *outMeta = meta;
        }
        return {};
    }

    if (static_cast<quint32>(rawPayload.size()) > VBL2_MAX_PAYLOAD_BYTES) {
        meta.error = tr("Binary payload size (%1 B) exceeds maximum safe IRAM/U5 slot budget (%2 B / 0x2B000).")
                         .arg(rawPayload.size())
                         .arg(VBL2_MAX_PAYLOAD_BYTES);
        if (outMeta) {
            *outMeta = meta;
        }
        return {};
    }

    const quint32 payloadCrc = computeCrc32(rawPayload);
    QByteArray header(VBL2_HEADER_SIZE, '\0');
    auto* dst = reinterpret_cast<uchar*>(header.data());
    writeU32Le(&dst[0], VBL2_MAGIC);
    writeU16Le(&dst[4], VBL2_HEADER_VERSION);
    writeU16Le(&dst[6], VBL2_BOARD_ARIES_V3);
    writeU32Le(&dst[8], VBL2_LOAD_ADDR);
    writeU32Le(&dst[12], static_cast<quint32>(rawPayload.size()));
    writeU32Le(&dst[16], payloadCrc);
    writeU32Le(&dst[20], fwVersion);
    writeU32Le(&dst[24], 0U);
    const quint32 hdrCrc = computeCrc32(header.left(28));
    writeU32Le(&dst[28], hdrCrc);

    meta.valid = true;
    meta.alreadyWrapped = false;
    meta.length = static_cast<quint32>(rawPayload.size());
    meta.crc32 = payloadCrc;
    meta.fwVersion = fwVersion;
    meta.hdrCrc32 = hdrCrc;
    meta.sha256Hex = QString::fromLatin1(QCryptographicHash::hash(rawPayload, QCryptographicHash::Sha256).toHex());
    if (outMeta) {
        *outMeta = meta;
    }

    QByteArray wrapped;
    wrapped.reserve(VBL2_HEADER_SIZE + rawPayload.size());
    wrapped.append(header);
    wrapped.append(rawPayload);
    return wrapped;
}

bool VEGAFlasherController::verifyVbl2(const QByteArray& imageBytes, Vbl2Metadata* outMeta, QByteArray* outPayload)
{
    Vbl2Metadata meta;
    if (imageBytes.size() <= VBL2_HEADER_SIZE) {
        meta.error = tr("Image too small to contain a valid 32-byte VBL2 header and payload.");
        if (outMeta) {
            *outMeta = meta;
        }
        return false;
    }

    const auto* src = reinterpret_cast<const uchar*>(imageBytes.constData());
    const quint32 magic = readU32Le(&src[0]);
    const quint16 hdrVer = readU16Le(&src[4]);
    const quint16 boardId = readU16Le(&src[6]);
    const quint32 loadAddr = readU32Le(&src[8]);
    const quint32 length = readU32Le(&src[12]);
    const quint32 crc32 = readU32Le(&src[16]);
    const quint32 fwVer = readU32Le(&src[20]);
    const quint32 hdrCrc = readU32Le(&src[28]);

    if (magic != VBL2_MAGIC) {
        meta.error = tr("Invalid VBL2 magic (%1).").arg(formatHex32(magic));
    } else if (hdrVer != VBL2_HEADER_VERSION) {
        meta.error = tr("Unsupported VBL2 header version %1.").arg(hdrVer);
    } else if (boardId != VBL2_BOARD_ARIES_V3) {
        meta.error = tr("Unsupported board_id 0x%1 (expected 0x4133).").arg(boardId, 4, 16, QLatin1Char('0'));
    } else if (loadAddr != VBL2_LOAD_ADDR) {
        meta.error = tr("Invalid VBL2 load_addr %1 (expected 0x00210000).").arg(formatHex32(loadAddr));
    } else if ((length == 0U) || (length > VBL2_MAX_PAYLOAD_BYTES)) {
        meta.error =
            tr("VBL2 payload length (%1 B) outside safe slot limit (1..%2 B).").arg(length).arg(VBL2_MAX_PAYLOAD_BYTES);
    } else if (static_cast<quint32>(imageBytes.size()) != (static_cast<quint32>(VBL2_HEADER_SIZE) + length)) {
        meta.error = tr("VBL2 file length (%1 B) does not match 32 + payload (%2 B).")
                         .arg(imageBytes.size())
                         .arg(VBL2_HEADER_SIZE + length);
    } else if (computeCrc32(imageBytes.left(28)) != hdrCrc) {
        meta.error = tr("VBL2 header CRC-32 mismatch.");
    } else {
        const QByteArray payload = imageBytes.mid(VBL2_HEADER_SIZE, static_cast<qsizetype>(length));
        if (computeCrc32(payload) != crc32) {
            meta.error = tr("VBL2 payload CRC-32 mismatch (corrupt binary).");
        } else {
            meta.valid = true;
            meta.alreadyWrapped = true;
            meta.length = length;
            meta.crc32 = crc32;
            meta.fwVersion = fwVer;
            meta.hdrCrc32 = hdrCrc;
            meta.sha256Hex = QString::fromLatin1(QCryptographicHash::hash(payload, QCryptographicHash::Sha256).toHex());
            if (outMeta) {
                *outMeta = meta;
            }
            if (outPayload) {
                *outPayload = payload;
            }
            return true;
        }
    }

    if (outMeta) {
        *outMeta = meta;
    }
    return false;
}

bool VEGAFlasherController::desktopProcessSupported() const
{
#if QT_CONFIG(process) && !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
    return true;
#else
    return false;
#endif
}

bool VEGAFlasherController::canReboot() const
{
    return _vehicle && _telemetry && _telemetry->linkActive() && !_vehicle->armed() && !_telemetry->armed();
}

QString VEGAFlasherController::_resolveLocalPath(const QString& pathOrUrl)
{
    const QString trimmed = pathOrUrl.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    const QUrl url(trimmed);
    if (url.isLocalFile()) {
        return url.toLocalFile();
    }
    return trimmed;
}

bool VEGAFlasherController::inspectFirmwareFile(const QString& filePathOrUrl)
{
    const QString localPath = _resolveLocalPath(filePathOrUrl);
    _selectedImagePath = localPath;
    _imageValid = false;
    _alreadyVbl2 = false;
    _payloadSizeBytes = 0;
    _payloadCrc32Hex.clear();
    _payloadSha256Hex.clear();
    _vbl2Summary.clear();
    _imageError.clear();
    _vbl2ImageBytes.clear();

    if (localPath.isEmpty()) {
        _imageError = tr("Select a firmware .bin file.");
        emit imageStateChanged();
        return false;
    }

    QFile file(localPath);
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        _imageError = tr("Unable to open firmware file: %1").arg(file.errorString());
        emit imageStateChanged();
        return false;
    }

    const qint64 maxAllowedRead = static_cast<qint64>(VBL2_HEADER_SIZE) + static_cast<qint64>(VBL2_MAX_PAYLOAD_BYTES);
    if (file.size() <= 0) {
        _imageError = tr("Firmware binary is empty (0 bytes).");
        emit imageStateChanged();
        return false;
    }
    if (file.size() > (maxAllowedRead + 4096)) {
        _imageError = tr("Firmware file (%1 B) exceeds maximum 0x2B000 (%2 B) application slot preserving U5 params.")
                          .arg(file.size())
                          .arg(VBL2_MAX_PAYLOAD_BYTES);
        emit imageStateChanged();
        return false;
    }

    const QByteArray rawBytes = file.readAll();
    file.close();

    Vbl2Metadata meta;
    const bool hasVbl2Prefix =
        (rawBytes.size() >= 4) && (readU32Le(reinterpret_cast<const uchar*>(rawBytes.constData())) == VBL2_MAGIC);
    if (hasVbl2Prefix) {
        if (!verifyVbl2(rawBytes, &meta)) {
            _imageError = meta.error;
            emit imageStateChanged();
            return false;
        }
        _vbl2ImageBytes = rawBytes;
    } else {
        _vbl2ImageBytes = packVbl2(rawBytes, 0x00020000U, &meta);
        if (!meta.valid || _vbl2ImageBytes.isEmpty()) {
            _imageError = meta.error;
            emit imageStateChanged();
            return false;
        }
    }

    _imageValid = true;
    _alreadyVbl2 = meta.alreadyWrapped;
    _payloadSizeBytes = static_cast<int>(meta.length);
    _payloadCrc32Hex = formatHex32(meta.crc32);
    _payloadSha256Hex = meta.sha256Hex;
    _vbl2Summary = meta.alreadyWrapped
                       ? tr("Verified VBL2 container (%1 B payload, board 0x4133, load 0x00210000)").arg(meta.length)
                       : tr("Wrapped raw binary into VBL2 (%1 B payload + 32 B header = %2 B)")
                             .arg(meta.length)
                             .arg(_vbl2ImageBytes.size());

    emit imageStateChanged();
    return true;
}

bool VEGAFlasherController::stageToMicroSd(const QString& sdRootDirOrUrl, bool writeFlashReq)
{
    if (!_imageValid || _vbl2ImageBytes.isEmpty()) {
        _sdStageStatus = tr("Inspect a valid firmware image before staging to MicroSD.");
        emit stageStateChanged();
        return false;
    }

    const QString sdRoot = _resolveLocalPath(sdRootDirOrUrl);
    if (sdRoot.isEmpty() || !QFileInfo::exists(sdRoot) || !QFileInfo(sdRoot).isDir()) {
        _sdStageStatus = tr("Choose an existing MicroSD drive/mount folder.");
        emit stageStateChanged();
        return false;
    }

    QDir rootDir(sdRoot);
    const QString vegaDirPath = rootDir.filePath(QStringLiteral("VEGA"));
    if (!QDir().mkpath(vegaDirPath)) {
        _sdStageStatus = tr("Failed to create %1 directory on MicroSD.").arg(vegaDirPath);
        emit stageStateChanged();
        return false;
    }

    QDir vegaDir(vegaDirPath);
    const QString fwDestPath = vegaDir.filePath(QStringLiteral("FIRMWARE.BIN"));
    {
        QSaveFile out(fwDestPath);
        if (!out.open(QIODevice::WriteOnly) || (out.write(_vbl2ImageBytes) != _vbl2ImageBytes.size()) ||
            !out.commit()) {
            _sdStageStatus = tr("Failed writing %1: %2").arg(fwDestPath, out.errorString());
            emit stageStateChanged();
            return false;
        }
    }

    if (writeFlashReq) {
        QSaveFile reqOut(vegaDir.filePath(QStringLiteral("FLASH.REQ")));
        const QByteArray marker("FLASH\n");
        if (!reqOut.open(QIODevice::WriteOnly) || (reqOut.write(marker) != marker.size()) || !reqOut.commit()) {
            _sdStageStatus = tr("FIRMWARE.BIN written, but FLASH.REQ creation failed: %1").arg(reqOut.errorString());
            emit stageStateChanged();
            return false;
        }
    }

    _lastStagedFirmwarePath = fwDestPath;
    _sdStageStatus = writeFlashReq
                         ? tr("Staged %1 (%2 B VBL2) + FLASH.REQ — insert MicroSD with J12 shorted or reboot.")
                               .arg(fwDestPath)
                               .arg(_vbl2ImageBytes.size())
                         : tr("Staged %1 (%2 B VBL2) — insert MicroSD with J12 shorted or reboot.")
                               .arg(fwDestPath)
                               .arg(_vbl2ImageBytes.size());
    emit stageStateChanged();
    return true;
}

bool VEGAFlasherController::rebootVehicle(bool toBootloader)
{
    if (!canReboot() || !_vehicle) {
        _sdStageStatus = tr("Cannot reboot: link inactive or vehicle is armed.");
        emit stageStateChanged();
        return false;
    }

    const float p1 = toBootloader ? 3.0f : 1.0f;
    _vehicle->sendMavCommand(_vehicle->defaultComponentId(), MAV_CMD_PREFLIGHT_REBOOT_SHUTDOWN, true, p1);
    _sdStageStatus = toBootloader ? tr("Sent PREFLIGHT_REBOOT_SHUTDOWN(p1=3) for Stage-2 bootloader / MicroSD flash.")
                                  : tr("Sent PREFLIGHT_REBOOT_SHUTDOWN(p1=1) normal autopilot reboot.");
    emit stageStateChanged();
    return true;
}

bool VEGAFlasherController::runExternalFlasher(const QString& toolPathOrUrl, const QString& extraArgsText,
                                               bool pauseMavlinkLink)
{
#if QT_CONFIG(process)
    if (!desktopProcessSupported()) {
        _flasherStatus = tr("External flasher processes are only supported on desktop builds.");
        emit flasherStateChanged();
        return false;
    }
    if (_flasherRunning) {
        _flasherStatus = tr("Flasher process already running.");
        emit flasherStateChanged();
        return false;
    }

    const QString toolPath = _resolveLocalPath(toolPathOrUrl);
    if (toolPath.isEmpty() || !QFileInfo::exists(toolPath)) {
        _flasherStatus = tr("External flasher tool not found: %1").arg(toolPath);
        emit flasherStateChanged();
        return false;
    }

    _flasherLog.clear();
    _reconnectAfterFlash = false;
    _pausedLinkConfig.reset();

    if (pauseMavlinkLink && _vehicle && _vehicle->vehicleLinkManager()) {
        SharedLinkInterfacePtr link = _vehicle->vehicleLinkManager()->primaryLink().lock();
        if (link) {
            _pausedLinkConfig = link->linkConfiguration();
            LinkManager::instance()->setConnectionsSuspended(tr("External VEGA flasher active"));
            LinkManager::instance()->disconnectLink(link.get());
            _linkPausedForFlash = true;
            _reconnectAfterFlash = true;
            _flasherLog.append(tr("[QGC] Closed primary MAVLink link (%1)\n")
                                   .arg(_pausedLinkConfig ? _pausedLinkConfig->name() : tr("Serial")));
        }
    }

    QStringList args;
    const QString trimmedArgs = extraArgsText.trimmed();
    if (!trimmedArgs.isEmpty()) {
        args = QProcess::splitCommand(trimmedArgs);
    }

    QString program = toolPath;
    if (toolPath.endsWith(QLatin1String(".py"), Qt::CaseInsensitive)) {
        args.prepend(toolPath);
#ifdef Q_OS_WIN
        program = QStringLiteral("python");
#else
        program = QStringLiteral("python3");
#endif
    }

    _flasherRunning = true;
    _flasherStatus = tr("Running %1...").arg(QFileInfo(toolPath).fileName());
    _flasherLog.append(tr("[QGC] Starting: %1 %2\n").arg(program, args.join(QLatin1Char(' '))));
    emit flasherStateChanged();

    _process->start(program, args);
    return true;
#else
    Q_UNUSED(toolPathOrUrl);
    Q_UNUSED(extraArgsText);
    Q_UNUSED(pauseMavlinkLink);
    _flasherStatus = tr("External flasher requires desktop QProcess support.");
    emit flasherStateChanged();
    return false;
#endif
}

void VEGAFlasherController::cancelExternalFlasher()
{
#if QT_CONFIG(process)
    if (_process && _flasherRunning) {
        _flasherLog.append(tr("[QGC] Terminating external flasher process...\n"));
        _process->kill();
        emit flasherStateChanged();
    }
#endif
}

bool VEGAFlasherController::reconnectMavlinkAndVerify()
{
    if (_linkPausedForFlash) {
        LinkManager::instance()->setConnectionsAllowed();
        _linkPausedForFlash = false;
    }
    bool initiated = false;
    if (_pausedLinkConfig) {
        initiated = LinkManager::instance()->createConnectedLink(_pausedLinkConfig);
        _flasherLog.append(initiated ? tr("[QGC] Reopened MAVLink link: %1\n").arg(_pausedLinkConfig->name())
                                     : tr("[QGC] Failed to reopen MAVLink link: %1\n").arg(_pausedLinkConfig->name()));
    }
    Vehicle* const active = MultiVehicleManager::instance()->activeVehicle();
    if (active) {
        active->sendMavCommand(active->defaultComponentId(), MAV_CMD_REQUEST_AUTOPILOT_CAPABILITIES, false, 1.0f);
        _flasherLog.append(tr("[QGC] Requested AUTOPILOT_VERSION (#520) verification.\n"));
        initiated = true;
    }
    emit flasherStateChanged();
    return initiated;
}

void VEGAFlasherController::clearFlasherLog()
{
    _flasherLog.clear();
    emit flasherStateChanged();
}

void VEGAFlasherController::_onTelemetryChanged()
{
    emit vehicleStateChanged();
}

void VEGAFlasherController::_onArmedChanged()
{
    emit vehicleStateChanged();
}

#if QT_CONFIG(process)
void VEGAFlasherController::_onProcessReadyRead()
{
    if (!_process) {
        return;
    }
    const QString chunk = QString::fromLocal8Bit(_process->readAllStandardOutput());
    if (!chunk.isEmpty()) {
        _flasherLog.append(chunk);
        constexpr qsizetype kMaxLogChars = 32768;
        if (_flasherLog.size() > kMaxLogChars) {
            _flasherLog = _flasherLog.right(kMaxLogChars);
        }
        emit flasherStateChanged();
    }
}

void VEGAFlasherController::_onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    _onProcessReadyRead();
    _flasherRunning = false;
    const bool ok = (exitStatus == QProcess::NormalExit) && (exitCode == 0);
    _flasherStatus = ok ? tr("Flasher completed (exit code 0).") : tr("Flasher failed (exit code %1).").arg(exitCode);
    _flasherLog.append(QStringLiteral("[QGC] %1\n").arg(_flasherStatus));
    if (_reconnectAfterFlash) {
        _reconnectAfterFlash = false;
        (void) reconnectMavlinkAndVerify();
    }
    emit flasherStateChanged();
}

void VEGAFlasherController::_onProcessError(QProcess::ProcessError error)
{
    _flasherRunning = false;
    _flasherStatus = tr("Flasher launch error (%1): %2")
                         .arg(static_cast<int>(error))
                         .arg(_process ? _process->errorString() : QString());
    _flasherLog.append(QStringLiteral("[QGC] %1\n").arg(_flasherStatus));
    if (_reconnectAfterFlash) {
        _reconnectAfterFlash = false;
        (void) reconnectMavlinkAndVerify();
    }
    emit flasherStateChanged();
}
#endif
