#pragma once

#include <QtCore/QBitArray>
#include <QtCore/QFile>
#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QString>
#include <QtCore/QTimer>
#include <QtCore/QVariantList>
#include <QtQmlIntegration/QtQmlIntegration>

class VEGATelemetryModel;
class Vehicle;

/// MicroSD onboard flight log manager using standard MAVLink LOG_* (#117..#122).
class VEGAOnboardLogController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("")

    Q_PROPERTY(QVariantList entries READ entries NOTIFY entriesChanged)
    Q_PROPERTY(int logCount READ logCount NOTIFY entriesChanged)
    Q_PROPERTY(bool requestingList READ requestingList NOTIFY transferStateChanged)
    Q_PROPERTY(bool downloading READ downloading NOTIFY transferStateChanged)
    Q_PROPERTY(double downloadProgress READ downloadProgress NOTIFY transferStateChanged)
    Q_PROPERTY(int activeDownloadId READ activeDownloadId NOTIFY transferStateChanged)
    Q_PROPERTY(QString lastSavedPath READ lastSavedPath NOTIFY transferStateChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY transferStateChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY transferStateChanged)
    Q_PROPERTY(bool sdDetected READ sdDetected NOTIFY sdStateChanged)
    Q_PROPERTY(QString sdStateLabel READ sdStateLabel NOTIFY sdStateChanged)

public:
    explicit VEGAOnboardLogController(Vehicle* vehicle, VEGATelemetryModel* telemetry, QObject* parent = nullptr);
    ~VEGAOnboardLogController() override;

    QVariantList entries() const;

    int logCount() const { return static_cast<int>(_entries.size()); }

    bool requestingList() const { return _requestingList; }

    bool downloading() const { return _downloading; }

    double downloadProgress() const { return _downloadProgress; }

    int activeDownloadId() const { return _activeDownloadId; }

    QString lastSavedPath() const { return _lastSavedPath; }

    QString statusMessage() const { return _statusMessage; }

    QString errorString() const { return _errorString; }

    bool sdDetected() const;
    QString sdStateLabel() const;

    Q_INVOKABLE bool refreshLogs();
    Q_INVOKABLE bool downloadLog(int logId, const QString& destDir = QString());
    Q_INVOKABLE bool eraseAllLogs();
    Q_INVOKABLE void cancelTransfer();
    Q_INVOKABLE QString defaultSaveDirectory() const;

signals:
    void entriesChanged();
    void transferStateChanged();
    void sdStateChanged();
    void downloadCompleted(int logId, const QString& savedPath);

private slots:
    void _onLogEntry(uint32_t timeUtc, uint32_t size, uint16_t id, uint16_t numLogs, uint16_t lastLogNum);
    void _onLogData(uint32_t ofs, uint16_t id, uint8_t count, const uint8_t* data);
    void _onArmedChanged(bool armed);
    void _onTelemetryChanged();
    void _onTimeout();

private:
    struct LogItem
    {
        uint16_t id = 0;
        uint32_t timeUtc = 0;
        uint32_t size = 0;
        QString status;
    };

    bool _sendLogRequestList(uint16_t startId, uint16_t endId);
    bool _sendLogRequestData(uint16_t id, uint32_t ofs, uint32_t count);
    void _sendLogRequestEnd();
    void _requestNextMissingWindow();
    void _finishDownload(bool success, const QString& message);
    void _updateEntryStatus(uint16_t id, const QString& status);

    QPointer<Vehicle> _vehicle;
    QPointer<VEGATelemetryModel> _telemetry;
    QTimer _timeoutTimer;

    QList<LogItem> _entries;
    uint16_t _expectedTotal = 0;
    bool _requestingList = false;
    bool _downloading = false;
    double _downloadProgress = 0.0;
    int _activeDownloadId = -1;
    uint32_t _downloadSize = 0;
    uint32_t _receivedBytes = 0;
    qsizetype _windowEndChunk = 0;
    QBitArray _chunkReceived;
    QFile _downloadFile;
    QString _downloadFilePath;
    QString _lastSavedPath;
    QString _statusMessage;
    QString _errorString;
    int _retries = 0;
    int _emptyListRetries = 0;
    bool _pendingEmptyListRetry = false;
};
