#pragma once

#include <QtCore/QMutex>
#include <QtCore/QString>
#include <QtCore/QStringList>

#include "FirmwarePlugin.h"
#include "QGCMAVLink.h"

class AutoPilotPlugin;
class LinkInterface;
class ParameterMetaData;
class Vehicle;

/// FirmwarePlugin implementation for confirmed VEGA ARIES vehicles.
/// Preserves MAV_AUTOPILOT_GENERIC identity, exposes truthful firmware capabilities,
/// binds the 168 VEGA parameter metadata definitions, and provides scoped MAVLink
/// float-encoded Int32 parameter wire conversion.
class VEGAFirmwarePlugin : public FirmwarePlugin
{
    Q_OBJECT

public:
    explicit VEGAFirmwarePlugin(QObject* parent = nullptr);
    ~VEGAFirmwarePlugin() override;

    /// Returns true when customVersion matches confirmed VEGA ARIES identity (e.g. "ARIES020").
    [[nodiscard]] static bool isVegaCustomVersion(const QString& customVersion);

    /// Returns true only when vehicle is a confirmed live VEGA ARIES MAV_AUTOPILOT_GENERIC quadrotor.
    [[nodiscard]] static bool isVegaAriesVehicle(const Vehicle* vehicle);

    [[nodiscard]] static bool decodeVegaFloatEncodedInt32(float wireFloat, qint32& outValue);
    [[nodiscard]] static bool encodeVegaInt32AsFloat(qint32 value, float& outWireFloat);
    static bool convertIncomingParamValueMessage(mavlink_message_t* message, uint8_t targetComponent = 0);
    static bool convertOutgoingParamSetMessage(mavlink_message_t* message, uint8_t mavlinkChannel,
                                               uint8_t targetComponent = 0);

    AutoPilotPlugin* autopilotPlugin(Vehicle* vehicle) const override;
    bool isCapable(const Vehicle* vehicle, FirmwareCapabilities capabilities) const override;
    QStringList flightModes(Vehicle* vehicle) const override;
    QString flightMode(uint8_t base_mode, uint32_t custom_mode) const override;
    bool setFlightMode(const QString& flightMode, uint8_t* base_mode, uint32_t* custom_mode) const override;
    QList<MAV_CMD> supportedMissionCommands(QGCMAVLink::VehicleClass_t vehicleClass) const override;
    bool adjustIncomingMavlinkMessage(Vehicle* vehicle, mavlink_message_t* message) override;
    void adjustOutgoingMavlinkMessageThreadSafe(Vehicle* vehicle, LinkInterface* outgoingLink,
                                                mavlink_message_t* message) override;

    bool MAV_CMD_DO_SET_MODE_is_supported() const override { return true; }

    bool supportsArming(const Vehicle* vehicle) const override;
    bool supportsSetHome(const Vehicle* vehicle) const override;
    bool supportsMissionUpload(const Vehicle* vehicle) const override;
    bool isGuidedMode(const Vehicle* vehicle) const override;
    void setGuidedMode(Vehicle* vehicle, bool guidedMode) const override;
    void pauseVehicle(Vehicle* vehicle) const override;
    void guidedModeRTL(Vehicle* vehicle, bool smartRTL) const override;
    void guidedModeLand(Vehicle* vehicle) const override;
    void guidedModeTakeoff(Vehicle* vehicle, double takeoffAltRel) const override;
    void startTakeoff(Vehicle* vehicle) const override;
    QString pauseFlightMode() const override;
    QString takeOffFlightMode() const override;
    QString landFlightMode() const override;
    QString missionFlightMode() const override;
    QString rtlFlightMode() const override;

protected:
    QString _internalParameterMetaDataFile(const Vehicle* vehicle) const override;

    MAV_AUTOPILOT _autopilotType() const override { return MAV_AUTOPILOT_GENERIC; }

    ParameterMetaData* _createParameterMetaData() final;

private:
    QMutex _adjustOutgoingMavlinkMutex;
};
