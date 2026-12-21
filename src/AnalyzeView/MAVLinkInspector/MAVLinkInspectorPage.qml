import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import QtQuick.Window
import QtGraphs

import QGroundControl
import QGroundControl.Controls

AnalyzePage {
    id: root
    headerComponent:    headerComponent
    pageComponent:      pageComponent
    allowPopout:        true

    property var    curSystem:          controller ? controller.activeSystem : null
    property var    curMessage:         curSystem && curSystem.messages.count ? curSystem.messages.get(curSystem.selected) : null
    property int    curCompID:          0

    readonly property bool _hasVisibleMessage: curMessage !== null && (curCompID === 0 || curCompID === curMessage.compId)
    readonly property real _panelPad:          Math.round(ScreenTools.defaultFontPixelWidth * 0.9)
    readonly property real _listCompIDWidth:   Math.round(ScreenTools.defaultFontPixelWidth * 4.5)
    readonly property real _listHzWidth:       Math.round(ScreenTools.defaultFontPixelWidth * 6.5)
    readonly property real _listRowPad:        ScreenTools.defaultFontPixelWidth * 0.75
    readonly property real _listRowSpacing:    ScreenTools.defaultFontPixelWidth * 0.75

    QGCPalette { id: qgcPal; colorGroupEnabled: root.enabled }

    MAVLinkInspectorController {
        id: controller
    }

    function isCheckboxEnabled(isChecked, messageField, chart) {
        if (isChecked) {
            return true
        }
        if (!messageField || !messageField.selectable) {
            return false
        }
        if (messageField.series !== null) {
            return false
        }
        return chart.hasRoom
    }

    Component {
        id: headerComponent

        RowLayout {
            id:             header
            anchors.left:   parent.left
            anchors.right:  parent.right
            spacing:        ScreenTools.defaultFontPixelWidth

            QGCLabel {
                text:               qsTr("Inspect real time MAVLink messages.")
                Layout.fillWidth:   true
                Layout.minimumWidth: 0
                elide:              Text.ElideRight
            }

            RowLayout {
                Layout.alignment:   Qt.AlignRight | Qt.AlignVCenter
                spacing:            ScreenTools.defaultFontPixelWidth * 0.75
                visible:            curSystem ? controller.systemNames.length > 1 || curSystem.compIDsStr.length > 2 : false

                QGCComboBox {
                    id:             systemCombo
                    model:          controller.systemNames
                    sizeToContents: true
                    visible:        controller.systemNames.length > 1
                    onActivated: (index) => { controller.setActiveSystem(controller.systems.get(index).id) }

                    Connections {
                        target: controller
                        function onActiveSystemChanged() {
                            for (var systemIndex = 0; systemIndex < controller.systems.count; systemIndex++) {
                                if (controller.systems.get(systemIndex) == curSystem) {
                                    systemCombo.currentIndex = systemIndex
                                    curCompID = 0
                                    cidCombo.currentIndex = 0
                                    break
                                }
                            }
                        }
                    }
                }

                QGCComboBox {
                    id:             cidCombo
                    model:          curSystem ? curSystem.compIDsStr : []
                    sizeToContents: true
                    visible:        curSystem ? curSystem.compIDsStr.length > 2 : false
                    onActivated: (index) => {
                        if (curSystem && curSystem.compIDsStr.length > 1) {
                            if (index < 1) {
                                curCompID = 0
                            } else {
                                curCompID = curSystem.compIDs[index - 1]
                            }
                        }
                    }
                }
            }
        }
    }

    Component {
        id: pageComponent

        // Two-panel body sitting next to the Analyze Tools left sidebar.
        // Never place anchored overlay labels as direct children of RowLayout.
        RowLayout {
            id:         bodyLayout
            width:      root.availableWidth
            height:     root.availableHeight
            spacing:    ScreenTools.defaultFontPixelWidth

            // -----------------------------------------------------------------
            // Panel B: Message selection & frequency list
            // -----------------------------------------------------------------
            Rectangle {
                id:                     listPanel
                color:                  qgcPal.windowPanel
                border.color:           qgcPal.borderSubtle
                border.width:           1
                radius:                 ScreenTools.defaultBorderRadius
                clip:                   true
                Layout.fillHeight:      true
                Layout.preferredWidth:  Math.round(Math.max(
                                            ScreenTools.defaultFontPixelWidth * 28,
                                            Math.min(ScreenTools.defaultFontPixelWidth * 50,
                                                     bodyLayout.width * (bodyLayout.width < 900 ? 0.30 : 0.34))))
                Layout.minimumWidth:    Math.round(ScreenTools.defaultFontPixelWidth * 22)
                Layout.maximumWidth:    Math.round(Math.max(
                                            ScreenTools.defaultFontPixelWidth * 22,
                                            bodyLayout.width * 0.42))

                ColumnLayout {
                    anchors.fill:   parent
                    spacing:        0

                    // List panel title bar
                    Rectangle {
                        Layout.fillWidth:   true
                        implicitHeight:     Math.round(ScreenTools.defaultFontPixelHeight * 2.1)
                        color:              qgcPal.windowCard

                        RowLayout {
                            anchors.fill:           parent
                            anchors.leftMargin:     root._panelPad
                            anchors.rightMargin:    root._panelPad
                            spacing:                ScreenTools.defaultFontPixelWidth * 0.5

                            QGCLabel {
                                text:               qsTr("Messages")
                                font.bold:          true
                                Layout.fillWidth:   true
                                Layout.minimumWidth: 0
                                elide:              Text.ElideRight
                            }

                            QGCLabel {
                                text:               curSystem ? String(curSystem.messages.count) : "0"
                                color:              qgcPal.textSecondary
                                font.family:        ScreenTools.fixedFontFamily
                                font.pointSize:     ScreenTools.smallFontPointSize
                            }
                        }
                    }

                    // List column headers matching MAVLinkMessageButton geometry
                    Rectangle {
                        Layout.fillWidth:   true
                        implicitHeight:     Math.round(ScreenTools.defaultFontPixelHeight * 1.6)
                        color:              qgcPal.windowInset

                        RowLayout {
                            anchors.fill:           parent
                            anchors.leftMargin:     root._listRowPad
                            anchors.rightMargin:    root._listRowPad
                            spacing:                root._listRowSpacing

                            QGCLabel {
                                text:                   qsTr("Comp")
                                color:                  qgcPal.textSecondary
                                font.pointSize:         ScreenTools.smallFontPointSize
                                horizontalAlignment:    Text.AlignRight
                                elide:                  Text.ElideRight
                                Layout.preferredWidth:  root._listCompIDWidth
                                Layout.minimumWidth:    root._listCompIDWidth
                                Layout.maximumWidth:    root._listCompIDWidth
                            }

                            QGCLabel {
                                text:                   qsTr("Message")
                                color:                  qgcPal.textSecondary
                                font.pointSize:         ScreenTools.smallFontPointSize
                                elide:                  Text.ElideRight
                                Layout.fillWidth:       true
                                Layout.minimumWidth:    0
                            }

                            QGCLabel {
                                text:                   qsTr("Rate")
                                color:                  qgcPal.textSecondary
                                font.pointSize:         ScreenTools.smallFontPointSize
                                horizontalAlignment:    Text.AlignRight
                                elide:                  Text.ElideRight
                                Layout.preferredWidth:  root._listHzWidth
                                Layout.minimumWidth:    root._listHzWidth
                                Layout.maximumWidth:    root._listHzWidth
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth:   true
                        height:             1
                        color:              qgcPal.borderSubtle
                    }

                    // Independently scrollable message list
                    QGCFlickable {
                        id:                     buttonFlick
                        Layout.fillWidth:       true
                        Layout.fillHeight:      true
                        flickableDirection:     Flickable.VerticalFlick
                        clip:                   true
                        contentWidth:           width
                        contentHeight:          buttonCol.implicitHeight + root._panelPad

                        ColumnLayout {
                            id:                 buttonCol
                            width:              buttonFlick.width
                            spacing:            Math.round(ScreenTools.defaultFontPixelHeight * 0.15)

                            Item {
                                Layout.fillWidth:   true
                                height:             Math.round(ScreenTools.defaultFontPixelHeight * 0.2)
                            }

                            Repeater {
                                model: curSystem ? curSystem.messages : []

                                delegate: MAVLinkMessageButton {
                                    Layout.fillWidth:       true
                                    Layout.leftMargin:      ScreenTools.defaultFontPixelWidth * 0.35
                                    Layout.rightMargin:     ScreenTools.defaultFontPixelWidth * 0.35
                                    text:                   object.name + (object.fieldSelected ? " *" : "")
                                    compID:                 object.compId
                                    compIDWidth:            root._listCompIDWidth
                                    hzWidth:                root._listHzWidth
                                    checked:                curSystem ? (curSystem.selected === index) : false
                                    messageHz:              object.actualRateHz
                                    fieldPlotted:           object.fieldSelected
                                    visible:                curCompID === 0 || curCompID === compID
                                    onClicked: {
                                        if (curSystem) {
                                            curSystem.selected = index
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // -----------------------------------------------------------------
            // Panel C: Selected message metadata, field table & live charts
            // -----------------------------------------------------------------
            Rectangle {
                id:                 detailPanel
                color:              qgcPal.windowPanel
                border.color:       qgcPal.borderSubtle
                border.width:       1
                radius:             ScreenTools.defaultBorderRadius
                clip:               true
                Layout.fillWidth:   true
                Layout.fillHeight:  true
                Layout.minimumWidth: 0

                // Empty state lives inside detailPanel, never inside RowLayout
                QGCLabel {
                    objectName:             "mavlinkInspector_emptyState"
                    anchors.centerIn:       parent
                    width:                  Math.max(0, parent.width * 0.8)
                    visible:                !root._hasVisibleMessage
                    horizontalAlignment:    Text.AlignHCenter
                    wrapMode:               Text.WordWrap
                    color:                  qgcPal.textDisabled
                    text:                   !curSystem
                                                ? qsTr("Connect to a vehicle to inspect MAVLink messages.")
                                                : (curSystem.messages.count === 0
                                                    ? qsTr("Waiting for MAVLink messages…")
                                                    : (curCompID !== 0
                                                        ? qsTr("No messages are available for the selected component.")
                                                        : qsTr("Select a message to inspect its fields.")))
                }

                ColumnLayout {
                    anchors.fill:   parent
                    spacing:        0
                    visible:        root._hasVisibleMessage

                    // Message summary header card
                    Rectangle {
                        Layout.fillWidth:   true
                        implicitHeight:     metaCol.implicitHeight + root._panelPad * 1.4
                        color:              qgcPal.windowCard

                        ColumnLayout {
                            id:                     metaCol
                            anchors.left:           parent.left
                            anchors.right:          parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin:     root._panelPad
                            anchors.rightMargin:    root._panelPad
                            spacing:                ScreenTools.defaultFontPixelHeight * 0.4

                            QGCLabel {
                                Layout.fillWidth:       true
                                Layout.minimumWidth:    0
                                text:                   curMessage ? (curMessage.name + " (" + curMessage.id + ")") : ""
                                color:                  qgcPal.accent
                                font.bold:              true
                                font.pointSize:         ScreenTools.mediumFontPointSize
                                elide:                  Text.ElideRight
                            }

                            Flow {
                                Layout.fillWidth:   true
                                spacing:            ScreenTools.defaultFontPixelWidth * 2

                                Row {
                                    spacing: ScreenTools.defaultFontPixelWidth * 0.5
                                    QGCLabel {
                                        text:               qsTr("Component:")
                                        color:              qgcPal.textSecondary
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                    QGCLabel {
                                        text:               curMessage ? String(curMessage.compId) : ""
                                        font.family:        ScreenTools.fixedFontFamily
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                }

                                Row {
                                    spacing: ScreenTools.defaultFontPixelWidth * 0.5
                                    QGCLabel {
                                        text:               qsTr("Count:")
                                        color:              qgcPal.textSecondary
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                    QGCLabel {
                                        text:               curMessage ? String(curMessage.count) : ""
                                        font.family:        ScreenTools.fixedFontFamily
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                }

                                Row {
                                    spacing: ScreenTools.defaultFontPixelWidth * 0.5
                                    QGCLabel {
                                        text:               qsTr("Actual Rate:")
                                        color:              qgcPal.textSecondary
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                    QGCLabel {
                                        text:               curMessage ? (curMessage.actualRateHz.toFixed(1) + qsTr("Hz")) : ""
                                        font.family:        ScreenTools.fixedFontFamily
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                }

                                Row {
                                    spacing: ScreenTools.defaultFontPixelWidth * 0.5
                                    QGCLabel {
                                        text:               qsTr("Set Rate:")
                                        color:              qgcPal.textSecondary
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                    QGCComboBox {
                                        id:             msgRateCombo
                                        textRole:       "text"
                                        valueRole:      "value"
                                        sizeToContents: true
                                        model: [
                                            { value: -1, text: qsTr("Disabled") },
                                            { value: 0, text: qsTr("Default") },
                                            { value: 1, text: qsTr("1Hz") },
                                            { value: 2, text: qsTr("2Hz") },
                                            { value: 3, text: qsTr("3Hz") },
                                            { value: 4, text: qsTr("4Hz") },
                                            { value: 5, text: qsTr("5Hz") },
                                            { value: 6, text: qsTr("6Hz") },
                                            { value: 7, text: qsTr("7Hz") },
                                            { value: 8, text: qsTr("8Hz") },
                                            { value: 9, text: qsTr("9Hz") },
                                            { value: 10, text: qsTr("10Hz") },
                                            { value: 25, text: qsTr("25Hz") },
                                            { value: 50, text: qsTr("50Hz") },
                                            { value: 100, text: qsTr("100Hz") }
                                        ]
                                        Component.onCompleted: reset()
                                        onActivated: (index) => controller.setMessageInterval(currentValue)
                                        function reset() { currentIndex = indexOfValue(0) }
                                        Connections {
                                            target: root
                                            function onCurMessageChanged() { msgRateCombo.reset() }
                                        }
                                        Connections {
                                            target: curMessage
                                            function onTargetRateHzChanged() {
                                                const target_index = msgRateCombo.indexOfValue(curMessage.targetRateHz)
                                                if (target_index !== -1) {
                                                    msgRateCombo.currentIndex = target_index
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth:   true
                        height:             1
                        color:              qgcPal.borderSubtle
                    }

                    // Shared single-source-of-truth column geometry for sticky header + all rows
                    QtObject {
                        id: colSpec
                        readonly property real spacing:   Math.round(ScreenTools.defaultFontPixelWidth)
                        readonly property real padH:      Math.round(ScreenTools.defaultFontPixelWidth * 0.75)
                        readonly property real plotW:     Math.round(ScreenTools.defaultFontPixelWidth * 5.5)
                        readonly property real typeW:     Math.round(ScreenTools.defaultFontPixelWidth * 8.5)
                        readonly property real nameMinW:  Math.round(ScreenTools.defaultFontPixelWidth * 14)
                        readonly property real valueMinW: Math.round(ScreenTools.defaultFontPixelWidth * 10)
                        readonly property real minTableW: (padH * 2) + nameMinW + valueMinW + typeW + (plotW * 2) + (spacing * 4)
                        readonly property real tableW:    Math.max(minTableW, tableFlick.width)
                        readonly property real extraW:    Math.max(0, tableW - minTableW)
                        readonly property real nameW:     nameMinW + Math.round(extraW * 0.55)
                        readonly property real valueW:    valueMinW + (extraW - Math.round(extraW * 0.55))
                        readonly property real rowH:      Math.round(ScreenTools.defaultFontPixelHeight * 1.55)
                        readonly property real hdrH:      Math.round(ScreenTools.defaultFontPixelHeight * 1.55)
                    }

                    // Independently scrollable detail area (field table with CSS-sticky header + charts)
                    QGCFlickable {
                        id:                 detailFlick
                        Layout.fillWidth:   true
                        Layout.fillHeight:  true
                        flickableDirection: Flickable.VerticalFlick
                        clip:               true
                        contentWidth:       width
                        contentHeight:      detailContent.y + detailContent.height + root._panelPad

                        Component.onCompleted: contentY = 0

                        Connections {
                            target: root
                            function onCurMessageChanged() {
                                detailFlick.contentY = 0
                            }
                        }

                        Column {
                            id:                 detailContent
                            x:                  root._panelPad
                            y:                  Math.round(root._panelPad * 0.75)
                            width:              Math.max(0, detailFlick.width - root._panelPad * 2)
                            spacing:            ScreenTools.defaultFontPixelHeight

                            // Field table frame with horizontal scrolling and a sticky header that
                            // scrolls away cleanly when the user moves down into the charts.
                            Rectangle {
                                id:             tableFrame
                                width:          detailContent.width
                                height:         colSpec.hdrH + 1 + fieldTable.implicitHeight + 2
                                color:          qgcPal.windowCard
                                border.color:   qgcPal.borderSubtle
                                border.width:   1
                                clip:           true

                                QGCFlickable {
                                    id:                 tableFlick
                                    x:                  1
                                    y:                  colSpec.hdrH + 2
                                    width:              Math.max(0, parent.width - 2)
                                    height:             fieldTable.implicitHeight
                                    flickableDirection: Flickable.HorizontalFlick
                                    clip:               true
                                    contentWidth:       fieldTable.width
                                    contentHeight:      fieldTable.implicitHeight

                                    Column {
                                        id:     fieldTable
                                        width:  colSpec.tableW

                                        // Field data rows (identical colSpec widths)
                                        Repeater {
                                            model: curMessage ? curMessage.fields : []

                                            delegate: Rectangle {
                                                width:  colSpec.tableW
                                                height: colSpec.rowH
                                                color:  (index % 2 === 1) ? qgcPal.windowPanel : qgcPal.windowCard
                                                clip:   true

                                                RowLayout {
                                                    anchors.fill:           parent
                                                    anchors.leftMargin:     colSpec.padH
                                                    anchors.rightMargin:    colSpec.padH
                                                    spacing:                colSpec.spacing

                                                    QGCLabel {
                                                        text:                   object.name
                                                        verticalAlignment:      Text.AlignVCenter
                                                        elide:                  Text.ElideRight
                                                        clip:                   true
                                                        Layout.preferredWidth:  colSpec.nameW
                                                        Layout.minimumWidth:    colSpec.nameW
                                                        Layout.maximumWidth:    colSpec.nameW
                                                    }

                                                    QGCLabel {
                                                        text:                   object.value
                                                        font.family:            ScreenTools.fixedFontFamily
                                                        verticalAlignment:      Text.AlignVCenter
                                                        elide:                  Text.ElideRight
                                                        clip:                   true
                                                        Layout.preferredWidth:  colSpec.valueW
                                                        Layout.minimumWidth:    colSpec.valueW
                                                        Layout.maximumWidth:    colSpec.valueW
                                                    }

                                                    QGCLabel {
                                                        text:                   object.type
                                                        color:                  qgcPal.textSecondary
                                                        font.family:            ScreenTools.fixedFontFamily
                                                        font.pointSize:         ScreenTools.smallFontPointSize
                                                        verticalAlignment:      Text.AlignVCenter
                                                        elide:                  Text.ElideRight
                                                        clip:                   true
                                                        Layout.preferredWidth:  colSpec.typeW
                                                        Layout.minimumWidth:    colSpec.typeW
                                                        Layout.maximumWidth:    colSpec.typeW
                                                    }

                                                    Item {
                                                        Layout.preferredWidth:  colSpec.plotW
                                                        Layout.minimumWidth:    colSpec.plotW
                                                        Layout.maximumWidth:    colSpec.plotW
                                                        Layout.fillHeight:      true
                                                        clip:                   true

                                                        QGCCheckBox {
                                                            anchors.centerIn:   parent
                                                            checked:            object.series !== null && object.chartIndex === 0
                                                            enabled:            root.isCheckboxEnabled(checked, object, chart1)
                                                            onClicked: {
                                                                if (checked) {
                                                                    chart1.addDimension(object)
                                                                } else {
                                                                    chart1.delDimension(object)
                                                                }
                                                            }
                                                        }
                                                    }

                                                    Item {
                                                        Layout.preferredWidth:  colSpec.plotW
                                                        Layout.minimumWidth:    colSpec.plotW
                                                        Layout.maximumWidth:    colSpec.plotW
                                                        Layout.fillHeight:      true
                                                        clip:                   true

                                                        QGCCheckBox {
                                                            anchors.centerIn:   parent
                                                            checked:            object.series !== null && object.chartIndex === 1
                                                            enabled:            root.isCheckboxEnabled(checked, object, chart2)
                                                            onClicked: {
                                                                if (checked) {
                                                                    chart2.addDimension(object)
                                                                } else {
                                                                    chart2.delDimension(object)
                                                                }
                                                            }
                                                        }
                                                    }
                                                }

                                                Rectangle {
                                                    anchors.left:   parent.left
                                                    anchors.right:  parent.right
                                                    anchors.bottom: parent.bottom
                                                    height:         1
                                                    color:          qgcPal.borderSubtle
                                                    opacity:        0.5
                                                }
                                            }
                                        }
                                    }
                                }

                                // Sticky header pinned at top while scrolling field rows,
                                // then leaves cleanly before charts enter the viewport.
                                Rectangle {
                                    id:     tableHeader
                                    x:      1
                                    y:      Math.max(1, Math.min(1 + fieldTable.implicitHeight,
                                                Math.floor(detailFlick.contentY - detailContent.y - tableFrame.y)))
                                    z:      2
                                    width:  Math.max(0, parent.width - 2)
                                    height: colSpec.hdrH + 1
                                    color:  qgcPal.windowInset
                                    clip:   true

                                    RowLayout {
                                        x:              -tableFlick.contentX + colSpec.padH
                                        width:          Math.max(0, colSpec.tableW - colSpec.padH * 2)
                                        height:         parent.height - 1
                                        spacing:        colSpec.spacing

                                        QGCLabel {
                                            text:                   qsTr("Name")
                                            color:                  qgcPal.textSecondary
                                            font.bold:              true
                                            font.pointSize:         ScreenTools.smallFontPointSize
                                            verticalAlignment:      Text.AlignVCenter
                                            elide:                  Text.ElideRight
                                            clip:                   true
                                            Layout.preferredWidth:  colSpec.nameW
                                            Layout.minimumWidth:    colSpec.nameW
                                            Layout.maximumWidth:    colSpec.nameW
                                        }

                                        QGCLabel {
                                            text:                   qsTr("Value")
                                            color:                  qgcPal.textSecondary
                                            font.bold:              true
                                            font.pointSize:         ScreenTools.smallFontPointSize
                                            verticalAlignment:      Text.AlignVCenter
                                            elide:                  Text.ElideRight
                                            clip:                   true
                                            Layout.preferredWidth:  colSpec.valueW
                                            Layout.minimumWidth:    colSpec.valueW
                                            Layout.maximumWidth:    colSpec.valueW
                                        }

                                        QGCLabel {
                                            text:                   qsTr("Type")
                                            color:                  qgcPal.textSecondary
                                            font.bold:              true
                                            font.pointSize:         ScreenTools.smallFontPointSize
                                            verticalAlignment:      Text.AlignVCenter
                                            elide:                  Text.ElideRight
                                            clip:                   true
                                            Layout.preferredWidth:  colSpec.typeW
                                            Layout.minimumWidth:    colSpec.typeW
                                            Layout.maximumWidth:    colSpec.typeW
                                        }

                                        QGCLabel {
                                            text:                   qsTr("Plot 1")
                                            color:                  qgcPal.textSecondary
                                            font.bold:              true
                                            font.pointSize:         ScreenTools.smallFontPointSize
                                            horizontalAlignment:    Text.AlignHCenter
                                            verticalAlignment:      Text.AlignVCenter
                                            elide:                  Text.ElideRight
                                            clip:                   true
                                            Layout.preferredWidth:  colSpec.plotW
                                            Layout.minimumWidth:    colSpec.plotW
                                            Layout.maximumWidth:    colSpec.plotW
                                        }

                                        QGCLabel {
                                            text:                   qsTr("Plot 2")
                                            color:                  qgcPal.textSecondary
                                            font.bold:              true
                                            font.pointSize:         ScreenTools.smallFontPointSize
                                            horizontalAlignment:    Text.AlignHCenter
                                            verticalAlignment:      Text.AlignVCenter
                                            elide:                  Text.ElideRight
                                            clip:                   true
                                            Layout.preferredWidth:  colSpec.plotW
                                            Layout.minimumWidth:    colSpec.plotW
                                            Layout.maximumWidth:    colSpec.plotW
                                        }
                                    }

                                    Rectangle {
                                        anchors.left:   parent.left
                                        anchors.right:  parent.right
                                        anchors.bottom: parent.bottom
                                        height:         1
                                        color:          qgcPal.borderSubtle
                                    }
                                }
                            }

                            // Charts below the table (full detail width)
                            MAVLinkChart {
                                id:                     chart1
                                width:                  detailContent.width
                                height:                 visible ? ScreenTools.defaultFontPixelHeight * 20 : 0
                                inspectorController:    controller
                                chartIndex:             0
                            }

                            MAVLinkChart {
                                id:                     chart2
                                width:                  detailContent.width
                                height:                 visible ? ScreenTools.defaultFontPixelHeight * 20 : 0
                                inspectorController:    controller
                                chartIndex:             1
                            }
                        }
                    }
                }
            }
        }
    }
}
