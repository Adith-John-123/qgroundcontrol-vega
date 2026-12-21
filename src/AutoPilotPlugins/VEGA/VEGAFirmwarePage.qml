import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls

VEGAPageShell {
    id: root
    objectName: "vegaFirmware_root"

    property var activeVehicle: null
    property var capabilities: null
    property var telemetry: null
    property var flasherController: null

    property bool _writeFlashReq: false
    property bool _pauseMavlinkOnFlash: true

    readonly property bool _hasCaps: capabilities !== null
    readonly property var _flasher: root.flasherController
                                      ? root.flasherController
                                      : (root.activeVehicle && root.activeVehicle.autopilotPlugin
                                             ? root.activeVehicle.autopilotPlugin.flasherController
                                             : null)

    VEGAPageHeader {
        Layout.fillWidth: true
        title: qsTr("Firmware & Bootloader Flasher")
        description: qsTr("AUTOPILOT_VERSION identity, VBL2 MicroSD firmware staging, guarded bootloader reboot, and external flasher tools.")
    }

    VEGAPhaseNoticeBanner {
        Layout.fillWidth: true
        title: qsTr("VEGA ARIES v3.0 Two-Stage Flashing & J12 Safety")
        message: qsTr("Stage-2 Bootloader stores verified VBL2 images (<= 176,128 B / 0x2B000) in U5 Primary & Golden Fallback sectors without touching U5 parameter sectors (0x080000–0x09FFFF). Disarm before rebooting or opening serial flashers.")
    }

    // 1. Firmware Identity Card
    VEGACard {
        Layout.fillWidth: true
        title: qsTr("Firmware Identity")
        subtitle: qsTr("AUTOPILOT_VERSION identification fields")

        VEGAKeyValueRow {
            label: qsTr("Custom Firmware Identity")
            value: root._hasCaps ? root.capabilities.firmwareIdentityString : qsTr("Unknown")
            showStatus: root._hasCaps
            statusState: (root.activeVehicle && root.activeVehicle.vegaFirmware)
                             ? VEGACapabilityModel.Connected
                             : VEGACapabilityModel.NotYetVerified
            statusLabel: (root.activeVehicle && root.activeVehicle.vegaFirmware)
                             ? qsTr("Compatible")
                             : qsTr("Unverified")
            showDivider: true
        }

        VEGAKeyValueRow {
            label: qsTr("Board & Bootloader Platform")
            value: qsTr("VEGA ARIES v3.0 · THEJAS32 (board_id 0x4133)")
            detail: qsTr("Stage-2 VBL2 bootloader (0x00210000 load addr, max slot 0x2B000 / 176,128 B). Legacy VBL1 uploaders are incompatible and not used.")
            showDivider: true
        }

        VEGAKeyValueRow {
            label: qsTr("Flight Software Version")
            value: root._hasCaps ? root.capabilities.firmwareVersionString : qsTr("Unknown")
            showDivider: true
        }

        VEGAKeyValueRow {
            label: qsTr("Autopilot Classification")
            value: root._hasCaps ? root.capabilities.autopilotTypeLabel : qsTr("Unknown")
            showDivider: true
        }

        VEGAKeyValueRow {
            label: qsTr("Advertised MAVLink Capabilities")
            value: root._hasCaps ? root.capabilities.mavlinkCapabilitiesSummary : qsTr("Unknown")
            showDivider: false
        }
    }

    // 2. MicroSD VBL2 Export / Auto-Flash Stage
    VEGACard {
        objectName: "vegaFirmware_sdStageCard"
        Layout.fillWidth: true
        title: qsTr("MicroSD VBL2 Staging (/VEGA/FIRMWARE.BIN)")
        subtitle: qsTr("Inspect raw or VBL2-wrapped .bin images, verify CRC-32 & SHA-256, and stage to MicroSD")

        RowLayout {
            Layout.fillWidth: true
            spacing: VEGATheme.controlGap

            QGCTextField {
                id: binPathField
                objectName: "vegaFirmware_binPathField"
                Layout.fillWidth: true
                placeholderText: qsTr("Select firmware .bin (raw or VBL2)")
            }

            QGCButton {
                objectName: "vegaFirmware_browseBinBtn"
                text: qsTr("Browse .bin")
                onClicked: binFileDialog.openForLoad()
            }

            QGCButton {
                objectName: "vegaFirmware_inspectBtn"
                text: qsTr("Inspect / Wrap VBL2")
                enabled: root._flasher !== null && binPathField.text.trim() !== ""
                onClicked: {
                    if (root._flasher) {
                        root._flasher.inspectFirmwareFile(binPathField.text)
                    }
                }
            }
        }

        QGCFileDialog {
            id: binFileDialog
            title: qsTr("Select VEGA Firmware Image")
            nameFilters: [qsTr("Firmware Images (*.bin)"), qsTr("All Files (*)")]
            onAcceptedForLoad: (file) => {
                binPathField.text = file
                if (root._flasher) {
                    root._flasher.inspectFirmwareFile(file)
                }
                close()
            }
        }

        QGCLabel {
            objectName: "vegaFirmware_imageError"
            Layout.fillWidth: true
            visible: root._flasher !== null && root._flasher.imageError !== ""
            text: root._flasher ? root._flasher.imageError : ""
            color: VEGATheme.errorText
            font.pointSize: ScreenTools.smallFontPointSize
            wrapMode: Text.WordWrap
        }

        VEGAKeyValueRow {
            label: qsTr("Image Size & IRAM/U5 Slot Budget")
            value: (root._flasher && root._flasher.imageValid)
                       ? qsTr("%1 / %2 B (%3%)")
                             .arg(root._flasher.payloadSizeBytes)
                             .arg(root._flasher.maxPayloadBytes)
                             .arg((root._flasher.payloadSizeBytes * 100.0 / root._flasher.maxPayloadBytes).toFixed(1))
                       : qsTr("No verified image")
            detail: (root._flasher && root._flasher.imageValid) ? root._flasher.vbl2Summary
                                                                 : qsTr("Limit: 0x2B000 (176,128 B) preserves U5 param storage")
            showDivider: true
        }

        VEGAKeyValueRow {
            label: qsTr("Payload Checksums (CRC-32 / SHA-256)")
            value: (root._flasher && root._flasher.imageValid) ? root._flasher.payloadCrc32Hex : qsTr("--")
            detail: (root._flasher && root._flasher.imageValid)
                        ? qsTr("SHA-256: %1").arg(root._flasher.payloadSha256Hex)
                        : qsTr("IEEE CRC-32 (0xEDB88320) and SHA-256 computed on load")
            showDivider: true
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: VEGATheme.controlGap

            QGCTextField {
                id: sdPathField
                objectName: "vegaFirmware_sdPathField"
                Layout.fillWidth: true
                placeholderText: qsTr("Mounted MicroSD root folder (e.g. E:/ or /Volumes/SD)")
            }

            QGCButton {
                objectName: "vegaFirmware_browseSdBtn"
                text: qsTr("Choose SD Folder")
                onClicked: sdFolderDialog.openForLoad()
            }

            QGCButton {
                objectName: "vegaFirmware_stageSdBtn"
                text: qsTr("Write /VEGA/FIRMWARE.BIN")
                primary: root._flasher !== null && root._flasher.imageValid && sdPathField.text.trim() !== ""
                enabled: root._flasher !== null && root._flasher.imageValid && sdPathField.text.trim() !== ""
                onClicked: {
                    if (root._flasher) {
                        root._flasher.stageToMicroSd(sdPathField.text, root._writeFlashReq)
                    }
                }
            }
        }

        QGCFileDialog {
            id: sdFolderDialog
            title: qsTr("Select MicroSD Drive / Root Folder")
            selectFolder: true
            onAcceptedForLoad: (folder) => {
                sdPathField.text = folder
                close()
            }
        }

        QGCCheckBox {
            objectName: "vegaFirmware_flashReqCheckbox"
            Layout.fillWidth: true
            text: qsTr("Also write /VEGA/FLASH.REQ (forces re-flash even if U5 Primary has identical CRC-32)")
            checked: root._writeFlashReq
            onClicked: root._writeFlashReq = checked
        }

        Flow {
            Layout.fillWidth: true
            spacing: VEGATheme.controlGap

            QGCButton {
                objectName: "vegaFirmware_rebootBootloaderBtn"
                text: qsTr("Reboot to Bootloader (246 p1=3)")
                enabled: root._flasher !== null && root._flasher.canReboot
                onClicked: rebootBootloaderDialog.open()
            }

            QGCButton {
                objectName: "vegaFirmware_rebootNormalBtn"
                text: qsTr("Normal Reboot (246 p1=1)")
                enabled: root._flasher !== null && root._flasher.canReboot
                onClicked: {
                    if (root._flasher) {
                        root._flasher.rebootVehicle(false)
                    }
                }
            }
        }

        QGCLabel {
            objectName: "vegaFirmware_sdStageStatus"
            Layout.fillWidth: true
            visible: root._flasher !== null && root._flasher.sdStageStatus !== ""
            text: root._flasher ? root._flasher.sdStageStatus : ""
            color: VEGATheme.accent
            font.pointSize: ScreenTools.smallFontPointSize
            wrapMode: Text.WordWrap
        }
    }

    // 3. External vegaflasher / Serial Runner (QProcess)
    VEGACard {
        objectName: "vegaFirmware_externalRunnerCard"
        Layout.fillWidth: true
        title: qsTr("External Serial / vegaflasher Runner")
        subtitle: (root._flasher && root._flasher.desktopProcessSupported)
                      ? qsTr("Closes primary MAVLink serial link while external tool runs, then reopens and checks AUTOPILOT_VERSION")
                      : qsTr("Desktop-only feature (unavailable on mobile targets)")

        RowLayout {
            Layout.fillWidth: true
            spacing: VEGATheme.controlGap

            QGCTextField {
                id: toolPathField
                objectName: "vegaFirmware_toolPathField"
                Layout.fillWidth: true
                enabled: root._flasher !== null && root._flasher.desktopProcessSupported && !root._flasher.flasherRunning
                placeholderText: qsTr("Path to vegaflasher, flasher.bat, or load_ram.py")
            }

            QGCButton {
                objectName: "vegaFirmware_browseToolBtn"
                text: qsTr("Browse Tool")
                enabled: root._flasher !== null && root._flasher.desktopProcessSupported && !root._flasher.flasherRunning
                onClicked: toolFileDialog.openForLoad()
            }
        }

        QGCFileDialog {
            id: toolFileDialog
            title: qsTr("Select External Flasher Tool")
            nameFilters: [qsTr("Executables & Scripts (*.exe *.bat *.cmd *.py *.sh)"), qsTr("All Files (*)")]
            onAcceptedForLoad: (file) => {
                toolPathField.text = file
                close()
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: VEGATheme.controlGap

            QGCTextField {
                id: toolArgsField
                objectName: "vegaFirmware_toolArgsField"
                Layout.fillWidth: true
                enabled: root._flasher !== null && root._flasher.desktopProcessSupported && !root._flasher.flasherRunning
                placeholderText: qsTr("Arguments (e.g. COM5 C:/path/FIRMWARE.BIN)")
            }

            QGCButton {
                objectName: "vegaFirmware_runToolBtn"
                text: qsTr("Run Flasher")
                primary: true
                enabled: root._flasher !== null && root._flasher.desktopProcessSupported &&
                         !root._flasher.flasherRunning && toolPathField.text.trim() !== ""
                onClicked: {
                    if (root._flasher) {
                        root._flasher.runExternalFlasher(toolPathField.text, toolArgsField.text,
                                                         root._pauseMavlinkOnFlash)
                    }
                }
            }

            QGCButton {
                objectName: "vegaFirmware_abortToolBtn"
                text: qsTr("Abort")
                enabled: root._flasher !== null && root._flasher.flasherRunning
                onClicked: {
                    if (root._flasher) {
                        root._flasher.cancelExternalFlasher()
                    }
                }
            }

            QGCButton {
                objectName: "vegaFirmware_reconnectBtn"
                text: qsTr("Reconnect & Verify")
                enabled: root._flasher !== null && !root._flasher.flasherRunning
                onClicked: {
                    if (root._flasher) {
                        root._flasher.reconnectMavlinkAndVerify()
                    }
                }
            }
        }

        QGCCheckBox {
            Layout.fillWidth: true
            text: qsTr("Pause / close active MAVLink link before launching serial flasher and reopen afterward")
            enabled: root._flasher !== null && root._flasher.desktopProcessSupported && !root._flasher.flasherRunning
            checked: root._pauseMavlinkOnFlash
            onClicked: root._pauseMavlinkOnFlash = checked
        }

        QGCLabel {
            objectName: "vegaFirmware_toolStatus"
            Layout.fillWidth: true
            visible: root._flasher !== null && root._flasher.flasherStatus !== ""
            text: root._flasher ? root._flasher.flasherStatus : ""
            color: VEGATheme.textPrimary
            font.bold: true
            font.pointSize: ScreenTools.smallFontPointSize
            wrapMode: Text.WordWrap
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: ScreenTools.defaultFontPixelHeight * 9
            color: VEGATheme.bgInset
            border.width: 1
            border.color: VEGATheme.borderDivider
            radius: ScreenTools.defaultBorderRadius
            clip: true

            Flickable {
                anchors.fill: parent
                anchors.margins: 8
                contentWidth: width
                contentHeight: flasherLogLabel.implicitHeight
                clip: true

                QGCLabel {
                    id: flasherLogLabel
                    width: parent.width
                    text: (root._flasher && root._flasher.flasherLog !== "")
                              ? root._flasher.flasherLog
                              : qsTr("External flasher stdout/stderr output will stream here...")
                    color: VEGATheme.textSecondary
                    font.family: ScreenTools.fixedFontFamily
                    font.pointSize: ScreenTools.smallFontPointSize
                    wrapMode: Text.WrapAnywhere
                }
            }
        }
    }

    // 4. Recovery & J12 Jumper Reference Card
    VEGACard {
        objectName: "vegaFirmware_recoveryCard"
        Layout.fillWidth: true
        title: qsTr("Hardware Bootloader & Recovery Reference (J12 Jumper)")
        subtitle: qsTr("VEGA ARIES v3.0 recovery options if an update is interrupted")

        VEGAKeyValueRow {
            label: qsTr("J12 Open (Normal / RAM XMODEM)")
            detail: qsTr("Thejas32 ROM prints wait prompt and accepts UART0 XMODEM-CRC directly into IRAM (0x00210000). Use load_ram.py or TeraTerm after power cycle if Stage-2 bootloader is not installed.")
            showDivider: true
        }

        VEGAKeyValueRow {
            label: qsTr("J12 Shorted (Stage-2 / MicroSD Auto-Flash)")
            detail: qsTr("Boots Stage-2 VEGA FLASHER from U5 SPI flash (0x000000): checks MicroSD /VEGA/FIRMWARE.BIN (with /VEGA/FLASH.REQ override), backs up valid Primary to Golden Fallback (0x050000), flashes Primary, and verifies CRC-32 before jumping to IRAM.")
            showDivider: false
        }
    }

    Dialog {
        id: rebootBootloaderDialog
        title: qsTr("Reboot into Stage-2 Bootloader (MAV_CMD 246 p1=3)")
        width: Math.min(root.width * 0.7, ScreenTools.defaultFontPixelWidth * 56)
        modal: true
        standardButtons: Dialog.Yes | Dialog.Cancel

        onAccepted: {
            if (root._flasher) {
                root._flasher.rebootVehicle(true)
            }
        }

        contentItem: QGCLabel {
            text: qsTr("This sends MAV_CMD_PREFLIGHT_REBOOT_SHUTDOWN (p1=3) for warm bootloader entry and forced MicroSD /VEGA/FIRMWARE.BIN flashing. Ensure J12 is shorted (for persistent U5 boot) and your MicroSD card is inserted with a verified FIRMWARE.BIN before proceeding.")
            color: VEGATheme.warningText
            wrapMode: Text.WordWrap
        }
    }
}
