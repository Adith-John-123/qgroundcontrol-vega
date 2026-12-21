import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls

Item {
    id: root
    objectName: "vegaParams_root"

    property var activeVehicle: null
    property var capabilities: null
    property var parameterController: null

    readonly property var _controller: parameterController
                                         ? parameterController
                                         : (activeVehicle && activeVehicle.autopilotPlugin
                                                ? activeVehicle.autopilotPlugin.parameterController
                                                : null)
    readonly property var _selectedEntry: _controller ? _controller.selectedEntry : null
    readonly property bool _hasController: _controller !== null
    readonly property bool _splitSideBySide: root.width >= ScreenTools.defaultFontPixelWidth * 70
    readonly property bool _compactFilters: root.width < ScreenTools.defaultFontPixelWidth * 105
    readonly property bool _flashActive: _hasController && !_controller.calVolatile

    function _storageStateColor(entry) {
        if (!entry || entry.readOnly) {
            return VEGATheme.muted
        }
        if (entry.dirty || entry.rebootPending || entry.flashDirty) {
            return VEGATheme.warningText
        }
        return VEGATheme.textSecondary
    }

    function _writeStateColor(state) {
        switch (state) {
        case VEGAParameterController.WriteState.WriteConfirmed:
            return VEGATheme.statusHealthy
        case VEGAParameterController.WriteState.ModifiedLocally:
        case VEGAParameterController.WriteState.WritePending:
            return VEGATheme.statusWarning
        case VEGAParameterController.WriteState.WriteRejected:
        case VEGAParameterController.WriteState.WriteTimedOut:
        case VEGAParameterController.WriteState.ConnectionLost:
            return VEGATheme.statusFault
        case VEGAParameterController.WriteState.Loaded:
        default:
            return VEGATheme.textSecondary
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: VEGATheme.pageMarginH
        anchors.rightMargin: VEGATheme.pageMarginH
        anchors.topMargin: VEGATheme.pageMarginV
        anchors.bottomMargin: VEGATheme.pageMarginV
        spacing: VEGATheme.sectionSpacing * 0.85

        // Page header and status actions
        ColumnLayout {
            Layout.fillWidth: true
            spacing: ScreenTools.defaultFontPixelHeight * 0.25

            RowLayout {
                Layout.fillWidth: true
                spacing: VEGATheme.controlGap

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    spacing: VEGATheme.rowSpacing

                    QGCLabel {
                        Layout.fillWidth: true
                        text: qsTr("Parameters")
                        color: VEGATheme.textPrimary
                        font.pointSize: ScreenTools.largeFontPointSize * 0.95
                        font.bold: true
                    }

                    QGCLabel {
                        Layout.fillWidth: true
                        objectName: "vegaParams_readStatusLabel"
                        text: root._hasController ? root._controller.readStatusMessage : qsTr("Parameter controller unavailable.")
                        color: VEGATheme.textSecondary
                        font.pointSize: ScreenTools.defaultFontPointSize
                        wrapMode: Text.WordWrap
                    }
                }

                VEGAStatusText {
                    objectName: "vegaParams_readStateBadge"
                    Layout.alignment: Qt.AlignVCenter
                    capabilityState: {
                        if (!root._hasController) {
                            return VEGACapabilityModel.Unknown
                        }
                        switch (root._controller.readState) {
                        case VEGAParameterController.ReadState.Loaded:
                            return VEGACapabilityModel.Available
                        case VEGAParameterController.ReadState.PartialMissing:
                        case VEGAParameterController.ReadState.FailedTimeout:
                            return VEGACapabilityModel.NotYetVerified
                        case VEGAParameterController.ReadState.Disconnected:
                            return VEGACapabilityModel.NotDetected
                        default:
                            return VEGACapabilityModel.Unknown
                        }
                    }
                    labelOverride: root._hasController ? root._controller.readStateLabel : qsTr("Unavailable")
                }
            }

            Flow {
                Layout.fillWidth: true
                spacing: VEGATheme.controlGap

                QGCButton {
                    objectName: "vegaParams_saveFlashButton"
                    primary: root._hasController && root._controller.canSaveToFlash
                    text: (root._hasController && root._controller.storageOperationInProgress)
                              ? qsTr("Saving...")
                              : qsTr("Save to Flash")
                    enabled: root._hasController && root._controller.canSaveToFlash
                    onClicked: {
                        if (root._controller) {
                            root._controller.saveParametersToFlash()
                        }
                    }
                }

                QGCButton {
                    objectName: "vegaParams_resetDefaultsButton"
                    text: qsTr("Reset Defaults")
                    enabled: root._hasController && root.activeVehicle !== null && !root.activeVehicle.armed &&
                             !root._controller.writeInProgress && !root._controller.storageOperationInProgress
                    onClicked: resetDefaultsPopup.open()
                }

                QGCButton {
                    objectName: "vegaParams_exportButton"
                    text: qsTr("Export...")
                    enabled: root._hasController && root._controller.loadedCount > 0
                    onClicked: exportParamDialog.openForSave()
                }

                QGCButton {
                    objectName: "vegaParams_importButton"
                    text: qsTr("Import...")
                    enabled: root._hasController && root.activeVehicle !== null && !root.activeVehicle.armed &&
                             !root._controller.writeInProgress && !root._controller.storageOperationInProgress
                    onClicked: importParamDialog.openForLoad()
                }

                QGCButton {
                    objectName: "vegaParams_refreshButton"
                    text: (root._hasController &&
                           (root._controller.readState === VEGAParameterController.ReadState.FailedTimeout ||
                            root._controller.readState === VEGAParameterController.ReadState.PartialMissing))
                              ? qsTr("Retry Read")
                              : qsTr("Refresh")
                    enabled: root._hasController && !root._controller.writeInProgress &&
                             !root._controller.storageOperationInProgress
                    onClicked: {
                        if (root._controller) {
                            root._controller.refreshParameters()
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 1
                color: VEGATheme.borderDivider
            }
        }

        // Storage state banner
        VEGAPhaseNoticeBanner {
            objectName: "vegaParams_ramWarningBanner"
            Layout.fillWidth: true
            severity: (root._flashActive && root._controller.flashDirtyCount === 0 &&
                       root._controller.rebootRequiredCount === 0)
                          ? "healthy"
                          : "warning"
            title: root._flashActive
                       ? qsTr("A/B U5 Flash Storage Active (STOR_SEQ %1)").arg(root._controller.storSeq)
                       : qsTr("RAM-Only Parameter Storage (Volatile Fallback)")
            message: root._flashActive
                         ? qsTr("Changes write to active RAM first (%1 dirty in RAM, %2 reboot-required). Click Save to Flash (MAV_CMD_PREFLIGHT_STORAGE) to persist across reboot.")
                               .arg(root._controller.flashDirtyCount)
                               .arg(root._controller.rebootRequiredCount)
                         : qsTr("U5 flash is unavailable or inactive (CAL_VOLATILE = 1). Confirmed writes take effect in active RAM and will reset on reboot.")
        }

        // Dynamic operation status banner
        Rectangle {
            objectName: "vegaParams_statusBanner"
            Layout.fillWidth: true
            visible: root._hasController && root._controller.lastBannerMessage !== ""
            implicitHeight: statusBannerRow.implicitHeight + VEGATheme.cardPadding * 0.9
            color: VEGATheme.bgElevated
            border.width: 1
            border.color: VEGATheme.borderSubtle
            radius: ScreenTools.defaultBorderRadius * 2

            Rectangle {
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: 2
                color: root._hasController ? VEGATheme.accent : VEGATheme.borderSubtle
            }

            RowLayout {
                id: statusBannerRow
                anchors.fill: parent
                anchors.leftMargin: VEGATheme.cardPadding + 2
                anchors.rightMargin: VEGATheme.cardPadding
                anchors.topMargin: VEGATheme.cardHeaderPaddingV * 0.6
                anchors.bottomMargin: VEGATheme.cardHeaderPaddingV * 0.6
                spacing: VEGATheme.controlGap

                QGCLabel {
                    objectName: "vegaParams_statusBannerText"
                    Layout.fillWidth: true
                    text: root._hasController ? root._controller.lastBannerMessage : ""
                    color: VEGATheme.textPrimary
                    font.pointSize: ScreenTools.defaultFontPointSize
                    wrapMode: Text.WordWrap
                }
            }
        }

        // Responsive Search and Filter Controls
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: filterColumn.implicitHeight + VEGATheme.cardHeaderPaddingV * 1.4
            color: VEGATheme.bgSecondary
            border.width: 1
            border.color: VEGATheme.borderSubtle
            radius: ScreenTools.defaultBorderRadius * 2

            ColumnLayout {
                id: filterColumn
                anchors.fill: parent
                anchors.leftMargin: VEGATheme.cardPadding
                anchors.rightMargin: VEGATheme.cardPadding
                anchors.topMargin: VEGATheme.cardHeaderPaddingV * 0.7
                anchors.bottomMargin: VEGATheme.cardHeaderPaddingV * 0.7
                spacing: VEGATheme.cardBodySpacing

                RowLayout {
                    Layout.fillWidth: true
                    spacing: VEGATheme.controlGap

                    QGCTextField {
                        id: searchField
                        objectName: "vegaParams_searchField"
                        Layout.fillWidth: true
                        Layout.minimumWidth: ScreenTools.defaultFontPixelWidth * 16
                        placeholderText: qsTr("Search name, description, or category...")
                        text: root._hasController ? root._controller.searchText : ""
                        onTextChanged: {
                            if (root._controller && root._controller.searchText !== text) {
                                root._controller.searchText = text
                            }
                        }
                    }

                    QGCComboBox {
                        id: categoryCombo
                        objectName: "vegaParams_categoryFilter"
                        visible: !root._compactFilters
                        Layout.preferredWidth: ScreenTools.defaultFontPixelWidth * 16
                        model: root._hasController ? root._controller.availableCategories : [qsTr("All")]
                        currentIndex: {
                            if (!root._hasController) {
                                return 0
                            }
                            const idx = root._controller.availableCategories.indexOf(root._controller.categoryFilter)
                            return idx >= 0 ? idx : 0
                        }
                        onActivated: function(index) {
                            if (root._controller) {
                                root._controller.categoryFilter = textAt(index)
                            }
                        }
                    }

                    QGCComboBox {
                        id: typeCombo
                        objectName: "vegaParams_typeFilter"
                        visible: !root._compactFilters
                        Layout.preferredWidth: ScreenTools.defaultFontPixelWidth * 11
                        model: root._hasController ? root._controller.availableTypes : [qsTr("All")]
                        currentIndex: {
                            if (!root._hasController) {
                                return 0
                            }
                            const idx = root._controller.availableTypes.indexOf(root._controller.typeFilter)
                            return idx >= 0 ? idx : 0
                        }
                        onActivated: function(index) {
                            if (root._controller) {
                                root._controller.typeFilter = textAt(index)
                            }
                        }
                    }

                    QGCComboBox {
                        id: editableCombo
                        objectName: "vegaParams_editableFilter"
                        visible: !root._compactFilters
                        Layout.preferredWidth: ScreenTools.defaultFontPixelWidth * 12
                        model: ["All", "Writable", "Read-Only"]
                        currentIndex: root._hasController ? Math.max(0, model.indexOf(root._controller.editableFilter)) : 0
                        onActivated: function(index) {
                            if (root._controller) {
                                root._controller.editableFilter = textAt(index)
                            }
                        }
                    }

                    QGCComboBox {
                        id: stateCombo
                        objectName: "vegaParams_stateFilter"
                        visible: !root._compactFilters
                        Layout.preferredWidth: ScreenTools.defaultFontPixelWidth * 15
                        model: ["All", "Modified", "Flash Dirty", "Reboot Required", "Pending / Failed", "Missing"]
                        currentIndex: root._hasController ? Math.max(0, model.indexOf(root._controller.stateFilter)) : 0
                        onActivated: function(index) {
                            if (root._controller) {
                                root._controller.stateFilter = textAt(index)
                            }
                        }
                    }

                    QGCButton {
                        objectName: "vegaParams_clearFiltersButton"
                        text: qsTr("Clear")
                        onClicked: {
                            if (root._controller) {
                                root._controller.clearFilters()
                            }
                        }
                    }
                }

                Flow {
                    Layout.fillWidth: true
                    visible: root._compactFilters
                    spacing: VEGATheme.controlGap

                    QGCComboBox {
                        width: ScreenTools.defaultFontPixelWidth * 16
                        model: root._hasController ? root._controller.availableCategories : [qsTr("All")]
                        currentIndex: categoryCombo.currentIndex
                        onActivated: function(index) {
                            if (root._controller) {
                                root._controller.categoryFilter = textAt(index)
                            }
                        }
                    }

                    QGCComboBox {
                        width: ScreenTools.defaultFontPixelWidth * 11
                        model: root._hasController ? root._controller.availableTypes : [qsTr("All")]
                        currentIndex: typeCombo.currentIndex
                        onActivated: function(index) {
                            if (root._controller) {
                                root._controller.typeFilter = textAt(index)
                            }
                        }
                    }

                    QGCComboBox {
                        width: ScreenTools.defaultFontPixelWidth * 12
                        model: ["All", "Writable", "Read-Only"]
                        currentIndex: editableCombo.currentIndex
                        onActivated: function(index) {
                            if (root._controller) {
                                root._controller.editableFilter = textAt(index)
                            }
                        }
                    }

                    QGCComboBox {
                        width: ScreenTools.defaultFontPixelWidth * 15
                        model: ["All", "Modified", "Flash Dirty", "Reboot Required", "Pending / Failed", "Missing"]
                        currentIndex: stateCombo.currentIndex
                        onActivated: function(index) {
                            if (root._controller) {
                                root._controller.stateFilter = textAt(index)
                            }
                        }
                    }
                }
            }
        }

        // Main Split Browser: Parameter List + Detail & Editor
        GridLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            columns: root._splitSideBySide ? 2 : 1
            columnSpacing: VEGATheme.gridGap
            rowSpacing: VEGATheme.gridGap

            // Parameter List
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: root._splitSideBySide ? Math.round(root.width * 0.52) : -1
                Layout.minimumHeight: root._splitSideBySide ? 0 : ScreenTools.defaultFontPixelHeight * 9
                color: VEGATheme.bgSecondary
                border.width: 1
                border.color: VEGATheme.borderSubtle
                radius: ScreenTools.defaultBorderRadius * 2
                clip: true

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: VEGATheme.cardPadding * 0.8
                    spacing: VEGATheme.cardBodySpacing

                    QGCLabel {
                        objectName: "vegaParams_countLabel"
                        Layout.fillWidth: true
                        text: root._hasController
                                  ? qsTr("Showing %1 of %2 parameters (%3 loaded from vehicle)")
                                        .arg(root._controller.parameterModel.count)
                                        .arg(root._controller.expectedCount)
                                        .arg(root._controller.loadedCount)
                                  : qsTr("No parameter model loaded")
                        color: VEGATheme.textSecondary
                        font.pointSize: ScreenTools.smallFontPointSize
                    }

                    ListView {
                        id: paramListView
                        objectName: "vegaParams_listView"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        cacheBuffer: 0
                        spacing: ScreenTools.defaultFontPixelHeight * 0.35
                        model: root._hasController ? root._controller.parameterModel : null

                        ScrollBar.vertical: ScrollBar {
                            policy: ScrollBar.AsNeeded
                        }

                        delegate: Rectangle {
                            id: rowDelegate
                            required property var entry
                            required property int index

                            readonly property bool isSelected: root._selectedEntry !== null &&
                                                             root._selectedEntry.name === entry.name

                            objectName: "vegaParams_row_" + entry.name
                            width: Math.max(0, paramListView.width - ScreenTools.defaultFontPixelWidth * 0.9)
                            height: Math.max(Math.round(ScreenTools.defaultFontPixelHeight * 3.8),
                                             Math.ceil(rowContent.implicitHeight + VEGATheme.cardHeaderPaddingV * 1.4))
                            color: rowDelegate.isSelected ? VEGATheme.selectionSubtle : VEGATheme.bgElevated
                            border.width: 1
                            border.color: (rowDelegate.isSelected || rowMouse.containsMouse)
                                              ? VEGATheme.accent
                                              : VEGATheme.borderDivider
                            radius: ScreenTools.defaultBorderRadius

                            MouseArea {
                                id: rowMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    if (root._controller) {
                                        root._controller.selectParameter(rowDelegate.entry.name)
                                    }
                                }
                            }

                            RowLayout {
                                id: rowContent
                                anchors.fill: parent
                                anchors.leftMargin: VEGATheme.cardPadding * 0.8
                                anchors.rightMargin: VEGATheme.cardPadding * 0.8
                                anchors.topMargin: VEGATheme.rowPaddingV
                                anchors.bottomMargin: VEGATheme.rowPaddingV
                                spacing: VEGATheme.controlGap

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    spacing: VEGATheme.rowSpacing

                                    Flow {
                                        Layout.fillWidth: true
                                        spacing: ScreenTools.defaultFontPixelWidth * 0.6

                                        QGCLabel {
                                            text: rowDelegate.entry.name
                                            color: VEGATheme.textPrimary
                                            font.pointSize: ScreenTools.defaultFontPointSize
                                            font.bold: true
                                        }

                                        QGCLabel {
                                            text: rowDelegate.entry.group + " · " + rowDelegate.entry.typeLabel
                                            color: VEGATheme.textSecondary
                                            font.pointSize: ScreenTools.smallFontPointSize
                                        }

                                        QGCLabel {
                                            visible: rowDelegate.entry.readOnly
                                            text: qsTr("READ-ONLY")
                                            color: VEGATheme.muted
                                            font.pointSize: ScreenTools.smallFontPointSize * 0.92
                                            font.bold: true
                                        }

                                        QGCLabel {
                                            visible: !rowDelegate.entry.readOnly &&
                                                     (rowDelegate.entry.storageStateLabel !== "" &&
                                                      rowDelegate.entry.storageStateLabel !== "RAM-Only")
                                            text: rowDelegate.entry.storageStateLabel
                                            color: root._storageStateColor(rowDelegate.entry)
                                            font.pointSize: ScreenTools.smallFontPointSize * 0.92
                                            font.bold: rowDelegate.entry.flashDirty || rowDelegate.entry.rebootPending
                                        }

                                        QGCLabel {
                                            visible: rowDelegate.entry.dirty ||
                                                     rowDelegate.entry.writeState !== VEGAParameterController.WriteState.Loaded
                                            text: rowDelegate.entry.writeStateLabel
                                            color: root._writeStateColor(rowDelegate.entry.writeState)
                                            font.pointSize: ScreenTools.smallFontPointSize
                                        }
                                    }

                                    QGCLabel {
                                        Layout.fillWidth: true
                                        text: rowDelegate.entry.shortDescription
                                        color: VEGATheme.textSecondary
                                        font.pointSize: ScreenTools.smallFontPointSize
                                        elide: Text.ElideRight
                                    }
                                }

                                QGCLabel {
                                    text: rowDelegate.entry.confirmedDisplayValue
                                    color: VEGATheme.textPrimary
                                    font.pointSize: ScreenTools.defaultFontPointSize
                                    font.bold: true
                                }
                            }
                        }
                    }

                    QGCLabel {
                        Layout.fillWidth: true
                        visible: root._hasController && root._controller.parameterModel.count === 0
                        text: qsTr("No parameters match the current search and filter criteria.")
                        color: VEGATheme.textSecondary
                        font.pointSize: ScreenTools.defaultFontPointSize
                        horizontalAlignment: Text.AlignHCenter
                    }
                }
            }

            // Detail & Editor Pane
            Rectangle {
                objectName: "vegaParams_detailPane"
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: root._splitSideBySide ? Math.round(root.width * 0.48) : -1
                Layout.minimumHeight: root._splitSideBySide ? 0 : ScreenTools.defaultFontPixelHeight * 11
                color: VEGATheme.bgSecondary
                border.width: 1
                border.color: VEGATheme.borderSubtle
                radius: ScreenTools.defaultBorderRadius * 2
                clip: true

                QGCFlickable {
                    objectName: "vegaParams_detailFlickable"
                    anchors.fill: parent
                    anchors.margins: VEGATheme.cardPadding
                    contentWidth: width
                    contentHeight: detailColumn.implicitHeight + ScreenTools.defaultFontPixelHeight
                    flickableDirection: Flickable.VerticalFlick
                    boundsBehavior: Flickable.StopAtBounds
                    clip: true

                    ScrollBar.vertical: ScrollBar {
                        policy: ScrollBar.AsNeeded
                    }

                    ColumnLayout {
                        id: detailColumn
                        width: parent.width
                        spacing: VEGATheme.cardBodySpacing * 1.4
                        visible: root._selectedEntry !== null

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: VEGATheme.controlGap

                            QGCLabel {
                                objectName: "vegaParams_detailName"
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                text: root._selectedEntry ? root._selectedEntry.name : ""
                                color: VEGATheme.textPrimary
                                font.pointSize: ScreenTools.largeFontPointSize * 0.92
                                font.bold: true
                                wrapMode: Text.WordWrap
                            }

                            QGCLabel {
                                objectName: "vegaParams_detailWriteState"
                                Layout.alignment: Qt.AlignVCenter
                                text: root._selectedEntry ? root._selectedEntry.writeStateLabel : ""
                                color: root._selectedEntry
                                           ? root._writeStateColor(root._selectedEntry.writeState)
                                           : VEGATheme.textSecondary
                                font.pointSize: ScreenTools.smallFontPointSize
                                font.bold: true
                            }
                        }

                        QGCLabel {
                            objectName: "vegaParams_detailDescription"
                            Layout.fillWidth: true
                            text: root._selectedEntry ? root._selectedEntry.longDescription : ""
                            color: VEGATheme.textSecondary
                            font.pointSize: ScreenTools.defaultFontPointSize
                            wrapMode: Text.WordWrap
                        }

                        VEGAKeyValueRow {
                            label: qsTr("Confirmed Firmware RAM Value")
                            value: root._selectedEntry ? root._selectedEntry.confirmedDisplayValue : ""
                            detail: root._selectedEntry && !root._selectedEntry.presentOnVehicle
                                        ? qsTr("Not yet received from vehicle")
                                        : qsTr("Confirmed via MAVLink PARAM_VALUE")
                            labelColumnWidth: Math.round(ScreenTools.defaultFontPixelWidth * 19)
                            showDivider: true
                        }

                        VEGAKeyValueRow {
                            label: qsTr("Flash Baseline / Storage State")
                            value: root._selectedEntry
                                       ? qsTr("%1 · Flash %2").arg(root._selectedEntry.storageStateLabel).arg(root._selectedEntry.flashValue)
                                       : ""
                            valueColor: root._storageStateColor(root._selectedEntry)
                            detail: (root._selectedEntry && root._selectedEntry.rebootRequired)
                                        ? qsTr("Boot-latched parameter: reboot vehicle after saving to activate")
                                        : qsTr("Last confirmed flash baseline in U5 store")
                            labelColumnWidth: Math.round(ScreenTools.defaultFontPixelWidth * 19)
                            showDivider: true
                        }

                        VEGAKeyValueRow {
                            label: qsTr("Category / Firmware Index")
                            value: root._selectedEntry
                                       ? qsTr("%1 · #%2 · %3")
                                             .arg(root._selectedEntry.group)
                                             .arg(root._selectedEntry.index)
                                             .arg(root._selectedEntry.typeLabel)
                                       : ""
                            labelColumnWidth: Math.round(ScreenTools.defaultFontPixelWidth * 19)
                            showDivider: true
                        }

                        VEGAKeyValueRow {
                            label: qsTr("Valid Range / Default")
                            value: root._selectedEntry
                                       ? qsTr("[%1 .. %2] · Default: %3")
                                             .arg(root._selectedEntry.minValue)
                                             .arg(root._selectedEntry.maxValue)
                                             .arg(root._selectedEntry.defaultValue)
                                       : ""
                            detail: root._selectedEntry && root._selectedEntry.units !== ""
                                        ? qsTr("Units: %1 · Volatile RAM storage (resets on reboot)").arg(root._selectedEntry.units)
                                        : qsTr("Volatile RAM storage (resets on reboot)")
                            labelColumnWidth: Math.round(ScreenTools.defaultFontPixelWidth * 19)
                            showDivider: false
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            height: 1
                            color: VEGATheme.borderDivider
                        }

                        QGCLabel {
                            Layout.fillWidth: true
                            text: root._selectedEntry && root._selectedEntry.readOnly
                                      ? qsTr("Read-Only Parameter (Firmware Constant / Telemetry Flag)")
                                      : qsTr("Edit Parameter Value (Integer · RAM Only)")
                            color: VEGATheme.textPrimary
                            font.pointSize: ScreenTools.defaultFontPointSize
                            font.bold: true
                        }

                        // Enum preset selector when discrete choices exist
                        QGCComboBox {
                            objectName: "vegaParams_enumCombo"
                            Layout.fillWidth: true
                            visible: root._selectedEntry !== null && root._selectedEntry.hasEnumValues
                            enabled: root._selectedEntry !== null &&
                                     !root._selectedEntry.readOnly &&
                                     root._selectedEntry.presentOnVehicle &&
                                     !(root._controller && root._controller.writeInProgress)
                            model: {
                                if (!root._selectedEntry || !root._selectedEntry.hasEnumValues) {
                                    return []
                                }
                                var items = []
                                var opts = root._selectedEntry.enumOptions
                                for (var i = 0; i < opts.length; ++i) {
                                    items.push(opts[i].label + " (" + opts[i].value + ")")
                                }
                                return items
                            }
                            currentIndex: {
                                if (!root._selectedEntry || !root._selectedEntry.hasEnumValues) {
                                    return 0
                                }
                                var opts = root._selectedEntry.enumOptions
                                var draftNum = Number(root._selectedEntry.draftText)
                                for (var i = 0; i < opts.length; ++i) {
                                    if (opts[i].value === draftNum) {
                                        return i
                                    }
                                }
                                return 0
                            }
                            onActivated: function(index) {
                                if (root._controller && root._selectedEntry) {
                                    var opts = root._selectedEntry.enumOptions
                                    if (index >= 0 && index < opts.length) {
                                        root._controller.setDraftText(root._selectedEntry.name, String(opts[index].value))
                                    }
                                }
                            }
                        }

                        // Signed Int32 draft input
                        QGCTextField {
                            id: draftField
                            objectName: "vegaParams_draftInput"
                            Layout.fillWidth: true
                            text: root._selectedEntry ? root._selectedEntry.draftText : ""
                            enabled: root._selectedEntry !== null &&
                                     !root._selectedEntry.readOnly &&
                                     root._selectedEntry.presentOnVehicle &&
                                     !(root._controller && root._controller.writeInProgress)
                            placeholderText: qsTr("Enter signed Int32 value")
                            onTextEdited: {
                                if (root._controller && root._selectedEntry) {
                                    root._controller.setDraftText(root._selectedEntry.name, text)
                                }
                            }
                        }

                        // Validation or Firmware Status Box
                        Rectangle {
                            objectName: "vegaParams_detailStatusBox"
                            Layout.fillWidth: true
                            visible: root._selectedEntry !== null && root._selectedEntry.statusMessage !== ""
                            implicitHeight: detailStatusLabel.implicitHeight + VEGATheme.cardHeaderPaddingV * 1.1
                            color: VEGATheme.bgElevated
                            border.width: 1
                            border.color: root._selectedEntry
                                              ? (!root._selectedEntry.draftValid
                                                     ? VEGATheme.accent
                                                     : root._writeStateColor(root._selectedEntry.writeState))
                                              : VEGATheme.borderSubtle
                            radius: ScreenTools.defaultBorderRadius

                            QGCLabel {
                                id: detailStatusLabel
                                objectName: "vegaParams_detailStatusLabel"
                                anchors.fill: parent
                                anchors.margins: ScreenTools.defaultFontPixelHeight * 0.38
                                text: root._selectedEntry ? root._selectedEntry.statusMessage : ""
                                color: root._selectedEntry && !root._selectedEntry.draftValid
                                           ? VEGATheme.accent
                                           : VEGATheme.textPrimary
                                font.pointSize: ScreenTools.smallFontPointSize
                                wrapMode: Text.WordWrap
                            }
                        }

                        // Action Buttons
                        Flow {
                            Layout.fillWidth: true
                            spacing: VEGATheme.controlGap

                            QGCButton {
                                objectName: "vegaParams_applyButton"
                                text: qsTr("Apply to RAM")
                                primary: true
                                enabled: root.activeVehicle !== null && !root.activeVehicle.armed &&
                                         root._controller !== null &&
                                         root._selectedEntry !== null &&
                                         !root._selectedEntry.readOnly &&
                                         root._selectedEntry.presentOnVehicle &&
                                         root._selectedEntry.dirty &&
                                         root._selectedEntry.draftValid &&
                                         !root._controller.writeInProgress
                                onClicked: {
                                    if (root._controller && root._selectedEntry) {
                                        root._controller.applyParameter(root._selectedEntry.name)
                                    }
                                }
                            }

                            QGCButton {
                                objectName: "vegaParams_revertButton"
                                text: qsTr("Revert")
                                enabled: root._controller !== null &&
                                         root._selectedEntry !== null &&
                                         root._selectedEntry.dirty &&
                                         !root._controller.writeInProgress
                                onClicked: {
                                    if (root._controller && root._selectedEntry) {
                                        root._controller.revertDraft(root._selectedEntry.name)
                                    }
                                }
                            }

                            QGCButton {
                                objectName: "vegaParams_retryButton"
                                text: qsTr("Retry")
                                visible: root._selectedEntry !== null &&
                                         (root._selectedEntry.writeState === VEGAParameterController.WriteState.WriteTimedOut ||
                                          root._selectedEntry.writeState === VEGAParameterController.WriteState.ConnectionLost ||
                                          root._selectedEntry.writeState === VEGAParameterController.WriteState.WriteRejected)
                                enabled: root.activeVehicle !== null && !root.activeVehicle.armed &&
                                         root._controller !== null &&
                                         root._selectedEntry !== null &&
                                         root._selectedEntry.draftValid &&
                                         !root._controller.writeInProgress
                                onClicked: {
                                    if (root._controller && root._selectedEntry) {
                                        root._controller.retryWrite(root._selectedEntry.name)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    QGCFileDialog {
        id: exportParamDialog
        title: qsTr("Export VEGA Parameters")
        nameFilters: [qsTr("VEGA Parameters (*.params)"), qsTr("JSON Parameters (*.json)"), qsTr("All Files (*)")]
        onAcceptedForSave: (file) => {
            if (root._controller) {
                root._controller.exportParametersToFile(file)
            }
            close()
        }
    }

    QGCFileDialog {
        id: importParamDialog
        title: qsTr("Import VEGA Parameters")
        nameFilters: [qsTr("Parameter Files (*.params *.json)"), qsTr("All Files (*)")]
        onAcceptedForLoad: (file) => {
            if (root._controller) {
                root._controller.previewImportFromFile(file)
                importDiffPopup.open()
            }
            close()
        }
    }

    Popup {
        id: resetDefaultsPopup
        objectName: "vegaParams_resetDefaultsPopup"
        modal: true
        anchors.centerIn: Overlay.overlay
        width: Math.min(root.width * 0.85, ScreenTools.defaultFontPixelWidth * 48)
        padding: VEGATheme.cardPadding
        background: Rectangle {
            color: VEGATheme.bgSecondary
            border.width: 1
            border.color: VEGATheme.borderSubtle
            radius: ScreenTools.defaultBorderRadius * 2
        }

        ColumnLayout {
            width: parent.width
            spacing: VEGATheme.cardBodySpacing

            QGCLabel {
                Layout.fillWidth: true
                text: qsTr("Reset RAM Parameters to Firmware Defaults?")
                color: VEGATheme.textPrimary
                font.bold: true
                wrapMode: Text.WordWrap
            }

            QGCLabel {
                Layout.fillWidth: true
                text: qsTr("Sends MAV_CMD_PREFLIGHT_STORAGE (param1 = 2) to restore compiled defaults in RAM without erasing U5 flash. Click Save to Flash afterward if you want to overwrite stored flash.")
                color: VEGATheme.textSecondary
                font.pointSize: ScreenTools.smallFontPointSize
                wrapMode: Text.WordWrap
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: VEGATheme.controlGap

                Item { Layout.fillWidth: true }

                QGCButton {
                    text: qsTr("Cancel")
                    onClicked: resetDefaultsPopup.close()
                }

                QGCButton {
                    objectName: "vegaParams_confirmResetButton"
                    primary: true
                    text: qsTr("Reset Defaults")
                    onClicked: {
                        resetDefaultsPopup.close()
                        if (root._controller) {
                            root._controller.resetParametersToDefaults()
                        }
                    }
                }
            }
        }
    }

    Popup {
        id: importDiffPopup
        objectName: "vegaParams_importDiffPopup"
        modal: true
        anchors.centerIn: Overlay.overlay
        width: Math.min(root.width * 0.9, ScreenTools.defaultFontPixelWidth * 68)
        height: Math.min(root.height * 0.82, ScreenTools.defaultFontPixelHeight * 32)
        padding: VEGATheme.cardPadding
        background: Rectangle {
            color: VEGATheme.bgSecondary
            border.width: 1
            border.color: VEGATheme.borderSubtle
            radius: ScreenTools.defaultBorderRadius * 2
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: VEGATheme.cardBodySpacing

            QGCLabel {
                Layout.fillWidth: true
                text: qsTr("Parameter Import Diff Preview")
                color: VEGATheme.textPrimary
                font.bold: true
                font.pointSize: ScreenTools.largeFontPointSize * 0.9
            }

            QGCLabel {
                objectName: "vegaParams_importSummaryLabel"
                Layout.fillWidth: true
                text: root._hasController ? root._controller.importSummary : ""
                color: VEGATheme.textSecondary
                font.pointSize: ScreenTools.smallFontPointSize
                wrapMode: Text.WordWrap
            }

            ListView {
                objectName: "vegaParams_importDiffList"
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: VEGATheme.rowSpacing
                model: root._hasController ? root._controller.importPreviewItems : []

                delegate: Rectangle {
                    id: diffRow
                    required property var modelData
                    required property int index
                    width: ListView.view ? ListView.view.width : 0
                    implicitHeight: diffInner.implicitHeight + VEGATheme.cardHeaderPaddingV
                    color: VEGATheme.bgElevated
                    border.width: 1
                    border.color: diffRow.modelData.valid ? VEGATheme.borderDivider : VEGATheme.errorText
                    radius: ScreenTools.defaultBorderRadius

                    RowLayout {
                        id: diffInner
                        anchors.fill: parent
                        anchors.margins: VEGATheme.rowPaddingV
                        spacing: VEGATheme.controlGap

                        QGCCheckBox {
                            enabled: diffRow.modelData.valid
                            checked: diffRow.modelData.selected
                            onClicked: {
                                if (root._controller) {
                                    root._controller.setImportItemSelected(diffRow.index, checked)
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            QGCLabel {
                                Layout.fillWidth: true
                                text: qsTr("%1: %2 to %3")
                                          .arg(diffRow.modelData.name)
                                          .arg(diffRow.modelData.currentDisplay)
                                          .arg(diffRow.modelData.targetDisplay)
                                color: diffRow.modelData.valid ? VEGATheme.textPrimary : VEGATheme.errorText
                                font.bold: true
                                wrapMode: Text.WordWrap
                            }

                            QGCLabel {
                                visible: !diffRow.modelData.valid && diffRow.modelData.error !== ""
                                Layout.fillWidth: true
                                text: diffRow.modelData.error
                                color: VEGATheme.errorText
                                font.pointSize: ScreenTools.smallFontPointSize
                                wrapMode: Text.WordWrap
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: VEGATheme.controlGap

                Item { Layout.fillWidth: true }

                QGCButton {
                    text: qsTr("Cancel")
                    onClicked: {
                        importDiffPopup.close()
                        if (root._controller) {
                            root._controller.clearImportPreview()
                        }
                    }
                }

                QGCButton {
                    objectName: "vegaParams_applyImportButton"
                    primary: true
                    text: qsTr("Apply Valid Changes")
                    enabled: root._hasController && root._controller.importValidCount > 0 &&
                             !root._controller.writeInProgress
                    onClicked: {
                        importDiffPopup.close()
                        if (root._controller) {
                            root._controller.applyImportedParameters()
                        }
                    }
                }
            }
        }
    }
}
