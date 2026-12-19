#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QString>
#include <QtQmlIntegration/QtQmlIntegration>

#if QT_CONFIG(process)
#include <QtCore/QProcess>
#endif

#include "LinkConfiguration.h"

class VEGATelemetryModel;
class Vehicle;

/// Desktop-capable firmware staging (VBL2 / MicroSD) and external flasher controller for VEGA ARIES.
/// Validates image size against the IRAM / U5 application budget (<= 176,128 B), computes SHA-256 and
/// IEEE CRC-32 checksums, packages raw .bin images into VBL2 containers, exports /VEGA/FIRMWARE.BIN and
/// optional /VEGA/FLASH.REQ to MicroSD, triggers PREFLIGHT_REBOOT_SHUTDOWN (246), and runs external
/// vegaflasher/serial tools while safely closing and reopening the active MAVLink link.
class VEGAFlasherController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("")

    Q_PROPERTY(QString selectedImagePath READ selectedImagePath NOTIFY imageStateChanged)
    Q_PROPERTY(bool imageValid READ imageValid NOTIFY imageStateChanged)
    Q_PROPERTY(bool alreadyVbl2 READ alreadyVbl2 NOTIFY imageStateChanged)
    Q_PROPERTY(int payloadSizeBytes READ payloadSizeBytes NOTIFY imageStateChanged)
    Q_PROPERTY(int maxPayloadBytes READ maxPayloadBytes CONSTANT)
    Q_PROPERTY(QString payloadCrc32Hex READ payloadCrc32Hex NOTIFY imageStateChanged)
    Q_PROPERTY(QString payloadSha256Hex READ payloadSha256Hex NOTIFY imageStateChanged)
    Q_PROPERTY(QString vbl2Summary READ vbl2Summary NOTIFY imageStateChanged)
    Q_PROPERTY(QString imageError READ imageError NOTIFY imageStateChanged)

    Q_PROPERTY(QString sdStageStatus READ sdStageStatus NOTIFY stageStateChanged)
    Q_PROPERTY(QString lastStagedFirmwarePath READ lastStagedFirmwarePath NOTIFY stageStateChanged)

    Q_PROPERTY(bool desktopProcessSupported READ desktopProcessSupported CONSTANT)
    Q_PROPERTY(bool flasherRunning READ flasherRunning NOTIFY flasherStateChanged)
    Q_PROPERTY(bool linkPausedForFlash READ linkPausedForFlash NOTIFY flasherStateChanged)
    Q_PROPERTY(QString flasherStatus READ flasherStatus NOTIFY flasherStateChanged)
    Q_PROPERTY(QString flasherLog READ flasherLog NOTIFY flasherStateChanged)
    Q_PROPERTY(bool canReboot READ canReboot NOTIFY vehicleStateChanged)

public:
    static constexpr quint32 VBL2_MAGIC = 0x324C4256U;
    static constexpr quint16 VBL2_HEADER_VERSION = 1U;
    static constexpr quint16 VBL2_BOARD_ARIES_V3 = 0x4133U;
    static constexpr quint32 VBL2_LOAD_ADDR = 0x00210000U;
    static constexpr quint32 VBL2_MAX_PAYLOAD_BYTES = 0x0002B000U;  // 176,128 B preserves U5 param sectors
    static constexpr int VBL2_HEADER_SIZE = 32;

    struct Vbl2Metadata
    {
        bool valid = false;
        bool alreadyWrapped = false;
        quint32 length = 0;
        quint32 crc32 = 0;
        quint32 fwVersion = 0;
        quint32 hdrCrc32 = 0;
        QString sha256Hex;
        QString error;
    };

    explicit VEGAFlasherController(Vehicle* vehicle, VEGATelemetryModel* telemetry, QObject* parent = nullptr);
    ~VEGAFlasherController() override;

    static quint32 computeCrc32(const QByteArray& data);
    static QByteArray packVbl2(const QByteArray& rawPayload, quint32 fwVersion = 0x00020000U,
                               Vbl2Metadata* outMeta = nullptr);
    static bool verifyVbl2(const QByteArray& imageBytes, Vbl2Metadata* outMeta = nullptr,
                           QByteArray* outPayload = nullptr);

    QString selectedImagePath() const { return _selectedImagePath; }

    bool imageValid() const { return _imageValid; }

    bool alreadyVbl2() const { return _alreadyVbl2; }

    int payloadSizeBytes() const { return _payloadSizeBytes; }

    int maxPayloadBytes() const { return static_cast<int>(VBL2_MAX_PAYLOAD_BYTES); }

    QString payloadCrc32Hex() const { return _payloadCrc32Hex; }

    QString payloadSha256Hex() const { return _payloadSha256Hex; }

    QString vbl2Summary() const { return _vbl2Summary; }

    QString imageError() const { return _imageError; }

    QString sdStageStatus() const { return _sdStageStatus; }

    QString lastStagedFirmwarePath() const { return _lastStagedFirmwarePath; }

    bool desktopProcessSupported() const;

    bool flasherRunning() const { return _flasherRunning; }

    bool linkPausedForFlash() const { return _linkPausedForFlash; }

    QString flasherStatus() const { return _flasherStatus; }

    QString flasherLog() const { return _flasherLog; }

    bool canReboot() const;

    Q_INVOKABLE bool inspectFirmwareFile(const QString& filePathOrUrl);
    Q_INVOKABLE bool stageToMicroSd(const QString& sdRootDirOrUrl, bool writeFlashReq);
    Q_INVOKABLE bool rebootVehicle(bool toBootloader);
    Q_INVOKABLE bool runExternalFlasher(const QString& toolPathOrUrl, const QString& extraArgsText,
                                        bool pauseMavlinkLink = true);
    Q_INVOKABLE void cancelExternalFlasher();
    Q_INVOKABLE bool reconnectMavlinkAndVerify();
    Q_INVOKABLE void clearFlasherLog();

signals:
    void imageStateChanged();
    void stageStateChanged();
    void flasherStateChanged();
    void vehicleStateChanged();

private slots:
    void _onTelemetryChanged();
    void _onArmedChanged();
#if QT_CONFIG(process)
    void _onProcessReadyRead();
    void _onProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void _onProcessError(QProcess::ProcessError error);
#endif

private:
    static QString _resolveLocalPath(const QString& pathOrUrl);

    QPointer<Vehicle> _vehicle;
    QPointer<VEGATelemetryModel> _telemetry;

    QString _selectedImagePath;
    bool _imageValid = false;
    bool _alreadyVbl2 = false;
    int _payloadSizeBytes = 0;
    QString _payloadCrc32Hex;
    QString _payloadSha256Hex;
    QString _vbl2Summary;
    QString _imageError;
    QByteArray _vbl2ImageBytes;

    QString _sdStageStatus;
    QString _lastStagedFirmwarePath;

    bool _flasherRunning = false;
    bool _linkPausedForFlash = false;
    QString _flasherStatus;
    QString _flasherLog;
    SharedLinkConfigurationPtr _pausedLinkConfig;
    bool _reconnectAfterFlash = false;
#if QT_CONFIG(process)
    QProcess* _process = nullptr;
#endif
};
