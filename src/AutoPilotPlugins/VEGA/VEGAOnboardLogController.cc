#include "VEGAOnboardLogController.h"

#include <algorithm>

#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QLocale>
#include <QtCore/QStandardPaths>
#include <QtCore/QTimeZone>

#include "AppSettings.h"
#include "LinkInterface.h"
#include "MAVLinkLib.h"
#include "MAVLinkProtocol.h"
#include "QGCLoggingCategory.h"
#include "SettingsManager.h"
#include "VEGATelemetryModel.h"
#include "Vehicle.h"
#include "VehicleLinkManager.h"

QGC_LOGGING_CATEGORY(VEGAOnboardLogControllerLog, "AutoPilotPlugins.VEGA.VEGAOnboardLogController")

namespace {
constexpr uint32_t kLogChunkBytes = MAVLINK_MSG_LOG_DATA_FIELD_DATA_LEN;  // 90 bytes per MAVLink LOG_DATA
constexpr uint32_t kWindowChunks = 32;                                    // 2880 B request window
constexpr int kTimeoutMs = 1500;
constexpr int kMaxRetries = 3;
constexpr int kEmptyListMaxRetries = 2;
constexpr int kEmptyListRetryDelayMs = 250;

QString formatBytes(uint32_t bytes)
{
    if (bytes < 1024U) {
        return QStringLiteral("%1 B").arg(bytes);
    }
    if (bytes < (1024U * 1024U)) {
        return QStringLiteral("%1 KB").arg(static_cast<double>(bytes) / 1024.0, 0, 'f', 1);
    }
    return QStringLiteral("%1 MB").arg(static_cast<double>(bytes) / (1024.0 * 1024.0), 0, 'f', 2);
}

QString formatLogTime(uint32_t timeUtc)
{
    if (timeUtc == 0U) {
        return QStringLiteral("No GNSS timestamp");
    }
    return QDateTime::fromSecsSinceEpoch(timeUtc, QTimeZone::utc())
        .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss 'UTC'"));
}
}  // namespace

VEGAOnboardLogController::VEGAOnboardLogController(Vehicle* vehicle, VEGATelemetryModel* telemetry, QObject* parent)
    : QObject(parent)
    , _vehicle(vehicle)
    , _telemetry(telemetry)
{
    _timeoutTimer.setSingleShot(true);
    connect(&_timeoutTimer, &QTimer::timeout, this, &VEGAOnboardLogController::_onTimeout);

    if (_vehicle) {
        connect(_vehicle, &Vehicle::logEntry, this, &VEGAOnboardLogController::_onLogEntry);
        connect(_vehicle, &Vehicle::logData, this, &VEGAOnboardLogController::_onLogData);
        connect(_vehicle, &Vehicle::armedChanged, this, &VEGAOnboardLogController::_onArmedChanged);
    }
    if (_telemetry) {
        connect(_telemetry, &VEGATelemetryModel::telemetryChanged, this,
                &VEGAOnboardLogController::_onTelemetryChanged);
    }
}

VEGAOnboardLogController::~VEGAOnboardLogController()
{
    if (_downloading) {
        _sendLogRequestEnd();
        _downloadFile.close();
    }
}

QVariantList VEGAOnboardLogController::entries() const
{
    QVariantList result;
    result.reserve(_entries.size());
    for (const LogItem& item : _entries) {
        result.append(QVariantMap{
            {QStringLiteral("id"), static_cast<int>(item.id)},
            {QStringLiteral("timeUtc"), static_cast<qulonglong>(item.timeUtc)},
            {QStringLiteral("timeLabel"), formatLogTime(item.timeUtc)},
            {QStringLiteral("sizeBytes"), static_cast<qulonglong>(item.size)},
            {QStringLiteral("sizeLabel"), formatBytes(item.size)},
            {QStringLiteral("status"), item.status},
        });
    }
    return result;
}

bool VEGAOnboardLogController::sdDetected() const
{
    return _telemetry && _telemetry->sdStatusValid() && (_telemetry->sdStatus() >= 1) && (_telemetry->sdStatus() != 3);
}

QString VEGAOnboardLogController::sdStateLabel() const
{
    if (!_telemetry || !_telemetry->linkActive()) {
        return tr("Link inactive");
    }
    if (!_telemetry->sdStatusValid() || (_telemetry->sdStatus() <= 0)) {
        return tr("No MicroSD detected");
    }
    return _telemetry->sdStatusLabel();
}

QString VEGAOnboardLogController::defaultSaveDirectory() const
{
    QString dir;
    if (AppSettings* const appSettings = SettingsManager::instance()->appSettings()) {
        dir = appSettings->logSavePath();
    }
    if (dir.isEmpty()) {
        dir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    }
    if (dir.isEmpty()) {
        dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    }
    return dir;
}

bool VEGAOnboardLogController::refreshLogs()
{
    if (!_vehicle || (_telemetry && !_telemetry->linkActive())) {
        _errorString = tr("Cannot list MicroSD logs: vehicle link inactive.");
        emit transferStateChanged();
        return false;
    }
    if (_vehicle->armed()) {
        _errorString = tr("Disarm vehicle before requesting MicroSD logs.");
        emit transferStateChanged();
        return false;
    }
    if (_requestingList || _downloading) {
        _errorString = tr("Log transfer already in progress.");
        emit transferStateChanged();
        return false;
    }

    _entries.clear();
    _expectedTotal = 0;
    _retries = 0;
    _emptyListRetries = 0;
    _pendingEmptyListRetry = false;
    _errorString.clear();
    _statusMessage = tr("Requesting MicroSD log list (#117)...");
    emit entriesChanged();

    if (!_sendLogRequestList(0U, 0xFFFFU)) {
        _errorString = tr("Failed to send LOG_REQUEST_LIST.");
        emit transferStateChanged();
        return false;
    }

    _requestingList = true;
    _timeoutTimer.start(kTimeoutMs);
    emit transferStateChanged();
    return true;
}

bool VEGAOnboardLogController::downloadLog(int logId, const QString& destDir)
{
    if (!_vehicle || (_telemetry && !_telemetry->linkActive())) {
        _errorString = tr("Cannot download log: vehicle link inactive.");
        emit transferStateChanged();
        return false;
    }
    if (_vehicle->armed()) {
        _errorString = tr("Disarm vehicle before downloading MicroSD logs.");
        emit transferStateChanged();
        return false;
    }
    if (_downloading || _requestingList) {
        _errorString = tr("Another log transfer is active.");
        emit transferStateChanged();
        return false;
    }

    const auto it = std::find_if(_entries.cbegin(), _entries.cend(),
                                 [logId](const LogItem& item) { return static_cast<int>(item.id) == logId; });
    if (it == _entries.cend() || (it->size == 0U)) {
        _errorString = tr("Log #%1 is empty or not in the current list.").arg(logId);
        emit transferStateChanged();
        return false;
    }

    const QString targetDir = destDir.isEmpty() ? defaultSaveDirectory() : destDir;
    QDir dir(targetDir);
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        _errorString = tr("Failed to create log folder: %1").arg(targetDir);
        emit transferStateChanged();
        return false;
    }

    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"));
    const QString filePath = dir.filePath(QStringLiteral("vega_log_%1_%2.vlg").arg(logId).arg(stamp));
    _downloadFile.setFileName(filePath);
    if (!_downloadFile.open(QIODevice::WriteOnly)) {
        _errorString = tr("Failed to open destination file: %1").arg(_downloadFile.errorString());
        emit transferStateChanged();
        return false;
    }
    if (!_downloadFile.resize(it->size)) {
        _errorString = tr("Failed to allocate log file (%1 bytes).").arg(it->size);
        _downloadFile.close();
        (void) _downloadFile.remove();
        emit transferStateChanged();
        return false;
    }

    const uint32_t totalChunks = (it->size + kLogChunkBytes - 1U) / kLogChunkBytes;
    _chunkReceived = QBitArray(static_cast<qsizetype>(totalChunks), false);
    _activeDownloadId = logId;
    _downloadSize = it->size;
    _receivedBytes = 0;
    _downloadProgress = 0.0;
    _downloadFilePath = filePath;
    _downloading = true;
    _retries = 0;
    _errorString.clear();
    _statusMessage = tr("Downloading log #%1 (%2)...").arg(logId).arg(formatBytes(_downloadSize));
    _updateEntryStatus(static_cast<uint16_t>(logId), tr("Downloading"));

    _requestNextMissingWindow();
    emit transferStateChanged();
    return true;
}

bool VEGAOnboardLogController::eraseAllLogs()
{
    if (!_vehicle || (_telemetry && !_telemetry->linkActive())) {
        _errorString = tr("Cannot erase MicroSD logs: vehicle link inactive.");
        emit transferStateChanged();
        return false;
    }
    if (_vehicle->armed()) {
        _errorString = tr("Disarm vehicle before erasing MicroSD logs.");
        emit transferStateChanged();
        return false;
    }
    if (_downloading) {
        cancelTransfer();
    }

    SharedLinkInterfacePtr sharedLink = _vehicle->vehicleLinkManager()->primaryLink().lock();
    if (!sharedLink) {
        _errorString = tr("No primary link available.");
        emit transferStateChanged();
        return false;
    }

    mavlink_message_t msg{};
    (void) mavlink_msg_log_erase_pack_chan(
        MAVLinkProtocol::instance()->getSystemId(), MAVLinkProtocol::getComponentId(), sharedLink->mavlinkChannel(),
        &msg, static_cast<uint8_t>(_vehicle->id()), static_cast<uint8_t>(_vehicle->defaultComponentId()));
    if (!_vehicle->sendMessageOnLinkThreadSafe(sharedLink.get(), msg)) {
        _errorString = tr("Failed to transmit LOG_ERASE (#121).");
        emit transferStateChanged();
        return false;
    }

    _entries.clear();
    _errorString.clear();
    _statusMessage = tr("Sent MicroSD log erase (#121); refreshing list...");
    emit entriesChanged();
    emit transferStateChanged();
    return refreshLogs();
}

void VEGAOnboardLogController::cancelTransfer()
{
    _timeoutTimer.stop();
    _pendingEmptyListRetry = false;
    _emptyListRetries = 0;
    if (_downloading) {
        _sendLogRequestEnd();
        _finishDownload(false, tr("Log download canceled."));
        return;
    }
    if (_requestingList) {
        _requestingList = false;
        _statusMessage = tr("Log listing canceled.");
        emit transferStateChanged();
    }
}

bool VEGAOnboardLogController::_sendLogRequestList(uint16_t startId, uint16_t endId)
{
    if (!_vehicle) {
        return false;
    }
    SharedLinkInterfacePtr sharedLink = _vehicle->vehicleLinkManager()->primaryLink().lock();
    if (!sharedLink) {
        return false;
    }

    mavlink_message_t msg{};
    (void) mavlink_msg_log_request_list_pack_chan(MAVLinkProtocol::instance()->getSystemId(),
                                                  MAVLinkProtocol::getComponentId(), sharedLink->mavlinkChannel(), &msg,
                                                  static_cast<uint8_t>(_vehicle->id()),
                                                  static_cast<uint8_t>(_vehicle->defaultComponentId()), startId, endId);
    return _vehicle->sendMessageOnLinkThreadSafe(sharedLink.get(), msg);
}

bool VEGAOnboardLogController::_sendLogRequestData(uint16_t id, uint32_t ofs, uint32_t count)
{
    if (!_vehicle) {
        return false;
    }
    SharedLinkInterfacePtr sharedLink = _vehicle->vehicleLinkManager()->primaryLink().lock();
    if (!sharedLink) {
        return false;
    }

    mavlink_message_t msg{};
    (void) mavlink_msg_log_request_data_pack_chan(MAVLinkProtocol::instance()->getSystemId(),
                                                  MAVLinkProtocol::getComponentId(), sharedLink->mavlinkChannel(), &msg,
                                                  static_cast<uint8_t>(_vehicle->id()),
                                                  static_cast<uint8_t>(_vehicle->defaultComponentId()), id, ofs, count);
    return _vehicle->sendMessageOnLinkThreadSafe(sharedLink.get(), msg);
}

void VEGAOnboardLogController::_sendLogRequestEnd()
{
    if (!_vehicle) {
        return;
    }
    SharedLinkInterfacePtr sharedLink = _vehicle->vehicleLinkManager()->primaryLink().lock();
    if (!sharedLink) {
        return;
    }

    mavlink_message_t msg{};
    (void) mavlink_msg_log_request_end_pack_chan(
        MAVLinkProtocol::instance()->getSystemId(), MAVLinkProtocol::getComponentId(), sharedLink->mavlinkChannel(),
        &msg, static_cast<uint8_t>(_vehicle->id()), static_cast<uint8_t>(_vehicle->defaultComponentId()));
    (void) _vehicle->sendMessageOnLinkThreadSafe(sharedLink.get(), msg);
}

void VEGAOnboardLogController::_requestNextMissingWindow()
{
    if (!_downloading || _chunkReceived.isEmpty()) {
        return;
    }

    qsizetype firstMissing = -1;
    for (qsizetype i = 0; i < _chunkReceived.size(); ++i) {
        if (!_chunkReceived.testBit(i)) {
            firstMissing = i;
            break;
        }
    }

    if (firstMissing < 0) {
        _sendLogRequestEnd();
        _finishDownload(true, tr("Downloaded log #%1 to %2").arg(_activeDownloadId).arg(_downloadFilePath));
        return;
    }

    const uint32_t ofs = static_cast<uint32_t>(firstMissing) * kLogChunkBytes;
    const uint32_t remaining = (_downloadSize > ofs) ? (_downloadSize - ofs) : 0U;
    const uint32_t reqCount = qMin(remaining, kWindowChunks * kLogChunkBytes);
    const qsizetype windowChunkCount = static_cast<qsizetype>((reqCount + kLogChunkBytes - 1U) / kLogChunkBytes);
    _windowEndChunk = qMin(_chunkReceived.size(), firstMissing + windowChunkCount);
    (void) _sendLogRequestData(static_cast<uint16_t>(_activeDownloadId), ofs, reqCount);
    _timeoutTimer.start(kTimeoutMs);
}

void VEGAOnboardLogController::_finishDownload(bool success, const QString& message)
{
    _timeoutTimer.stop();
    const int finishedId = _activeDownloadId;
    if (_downloadFile.isOpen()) {
        _downloadFile.flush();
        _downloadFile.close();
        if (!success && !_downloadFilePath.isEmpty()) {
            (void) QFile::remove(_downloadFilePath);
        }
    }

    _downloading = false;
    _activeDownloadId = -1;
    if (success) {
        _downloadProgress = 1.0;
        _lastSavedPath = _downloadFilePath;
        _statusMessage = message;
        _errorString.clear();
        _updateEntryStatus(static_cast<uint16_t>(finishedId), tr("Downloaded"));
        emit downloadCompleted(finishedId, _lastSavedPath);
    } else {
        _downloadProgress = 0.0;
        _errorString = message;
        _statusMessage = tr("Download incomplete");
        if (finishedId >= 0) {
            _updateEntryStatus(static_cast<uint16_t>(finishedId), tr("Failed"));
        }
    }
    emit transferStateChanged();
}

void VEGAOnboardLogController::_updateEntryStatus(uint16_t id, const QString& status)
{
    for (LogItem& item : _entries) {
        if (item.id == id) {
            item.status = status;
            emit entriesChanged();
            return;
        }
    }
}

void VEGAOnboardLogController::_onLogEntry(uint32_t timeUtc, uint32_t size, uint16_t id, uint16_t numLogs,
                                           uint16_t lastLogNum)
{
    Q_UNUSED(lastLogNum);
    if (!_requestingList) {
        return;
    }

    _retries = 0;
    if (numLogs == 0U) {
        // Firmware can emit a single transient 0/0/0 LOG_ENTRY right after cold boot before SD listing settles.
        if ((id == 0U) && (lastLogNum == 0U) && (_emptyListRetries < kEmptyListMaxRetries) && _vehicle &&
            !_vehicle->armed() && (!_telemetry || _telemetry->linkActive())) {
            ++_emptyListRetries;
            _pendingEmptyListRetry = true;
            _statusMessage =
                tr("Empty log list received; retrying (%1/%2)...").arg(_emptyListRetries).arg(kEmptyListMaxRetries);
            _timeoutTimer.start(kEmptyListRetryDelayMs);
            emit transferStateChanged();
            return;
        }
        _timeoutTimer.stop();
        _pendingEmptyListRetry = false;
        _requestingList = false;
        _entries.clear();
        _statusMessage = tr("No flight logs present on MicroSD.");
        emit entriesChanged();
        emit transferStateChanged();
        return;
    }

    _pendingEmptyListRetry = false;
    _emptyListRetries = 0;

    _expectedTotal = numLogs;
    auto existing = std::find_if(_entries.begin(), _entries.end(), [id](const LogItem& item) { return item.id == id; });
    if (existing != _entries.end()) {
        existing->timeUtc = timeUtc;
        existing->size = size;
    } else {
        _entries.append(LogItem{id, timeUtc, size, tr("Available")});
        std::sort(_entries.begin(), _entries.end(), [](const LogItem& a, const LogItem& b) { return a.id < b.id; });
    }
    emit entriesChanged();

    if (_entries.size() >= static_cast<qsizetype>(_expectedTotal)) {
        _timeoutTimer.stop();
        _requestingList = false;
        _statusMessage = tr("%1 MicroSD log(s) listed.").arg(_entries.size());
        emit transferStateChanged();
    } else {
        _timeoutTimer.start(kTimeoutMs);
    }
}

void VEGAOnboardLogController::_onLogData(uint32_t ofs, uint16_t id, uint8_t count, const uint8_t* data)
{
    if (!_downloading || (static_cast<int>(id) != _activeDownloadId) || !data) {
        return;
    }
    if (((ofs % kLogChunkBytes) != 0U) || (ofs >= _downloadSize) || (count == 0U)) {
        return;
    }

    const qsizetype chunkIdx = static_cast<qsizetype>(ofs / kLogChunkBytes);
    if (chunkIdx >= _chunkReceived.size()) {
        return;
    }

    const uint32_t bytesToWrite = qMin<uint32_t>(count, _downloadSize - ofs);
    if (!_downloadFile.seek(ofs) ||
        (_downloadFile.write(reinterpret_cast<const char*>(data), bytesToWrite) != static_cast<qint64>(bytesToWrite))) {
        _sendLogRequestEnd();
        _finishDownload(false, tr("Disk write failure while saving log #%1.").arg(_activeDownloadId));
        return;
    }

    if (!_chunkReceived.testBit(chunkIdx)) {
        _chunkReceived.setBit(chunkIdx, true);
        _receivedBytes = qMin(_downloadSize, _receivedBytes + bytesToWrite);
    }

    _retries = 0;
    _downloadProgress = (_downloadSize > 0U)
                            ? qBound(0.0, static_cast<double>(_receivedBytes) / static_cast<double>(_downloadSize), 1.0)
                            : 1.0;

    if (_chunkReceived.count(true) == _chunkReceived.size()) {
        _sendLogRequestEnd();
        _finishDownload(true, tr("Downloaded log #%1 to %2").arg(_activeDownloadId).arg(_downloadFilePath));
        return;
    }

    // Request the next window whenever we finish the last chunk of the active window.
    if (((chunkIdx + 1) >= _windowEndChunk) && ((chunkIdx + 1) < _chunkReceived.size()) &&
        !_chunkReceived.testBit(chunkIdx + 1)) {
        _requestNextMissingWindow();
    } else {
        _timeoutTimer.start(kTimeoutMs);
    }
    emit transferStateChanged();
}

void VEGAOnboardLogController::_onArmedChanged(bool armed)
{
    if (armed && (_requestingList || _downloading)) {
        cancelTransfer();
        _errorString = tr("Log transfer canceled because vehicle armed.");
        emit transferStateChanged();
    }
}

void VEGAOnboardLogController::_onTelemetryChanged()
{
    if (_telemetry && !_telemetry->linkActive() && (_requestingList || _downloading)) {
        _timeoutTimer.stop();
        _pendingEmptyListRetry = false;
        _emptyListRetries = 0;
        _retries = 0;
        if (_downloading) {
            _finishDownload(false, tr("Link lost while downloading log #%1.").arg(_activeDownloadId));
        } else {
            _requestingList = false;
            _errorString = tr("Link lost while listing MicroSD logs.");
            _statusMessage = _errorString;
            emit transferStateChanged();
        }
    }
    emit sdStateChanged();
}

void VEGAOnboardLogController::_onTimeout()
{
    if (_downloading) {
        if (_retries < kMaxRetries) {
            ++_retries;
            _statusMessage = tr("Retrying missing log chunks (%1/%2)...").arg(_retries).arg(kMaxRetries);
            _requestNextMissingWindow();
            emit transferStateChanged();
        } else {
            _sendLogRequestEnd();
            _finishDownload(false, tr("Timed out downloading log #%1.").arg(_activeDownloadId));
        }
        return;
    }

    if (_requestingList) {
        if (!_vehicle || (_telemetry && !_telemetry->linkActive())) {
            _pendingEmptyListRetry = false;
            _requestingList = false;
            _errorString = tr("Link lost while listing MicroSD logs.");
            _statusMessage = _errorString;
            emit transferStateChanged();
            return;
        }
        if (_pendingEmptyListRetry) {
            _pendingEmptyListRetry = false;
            if (_sendLogRequestList(0U, 0xFFFFU)) {
                _timeoutTimer.start(kTimeoutMs);
                return;
            }
        } else if ((_retries < kMaxRetries) && _entries.isEmpty()) {
            ++_retries;
            _statusMessage = tr("Retrying LOG_REQUEST_LIST (%1/%2)...").arg(_retries).arg(kMaxRetries);
            if (_sendLogRequestList(0U, 0xFFFFU)) {
                _timeoutTimer.start(kTimeoutMs);
                emit transferStateChanged();
                return;
            }
        }
        _requestingList = false;
        if (_entries.isEmpty()) {
            _statusMessage = tr("No response to LOG_REQUEST_LIST (#117).");
        } else {
            _statusMessage = tr("Listed %1 of %2 log(s) before timeout.").arg(_entries.size()).arg(_expectedTotal);
        }
        emit transferStateChanged();
    }
}
