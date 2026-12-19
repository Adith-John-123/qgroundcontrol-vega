import QtQuick
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls

Rectangle {
    id: root
    objectName: "vegaConfig_root"
    color: VEGATheme.bgPrimary

    property var activeVehicle: null
    readonly property var autopilotPlugin: activeVehicle ? activeVehicle.autopilotPlugin : null
    readonly property var capabilities: (autopilotPlugin && autopilotPlugin.capabilities) ? autopilotPlugin.capabilities : null
    readonly property var telemetry: (autopilotPlugin && autopilotPlugin.telemetry) ? autopilotPlugin.telemetry : null
    readonly property var parameterController: (autopilotPlugin && autopilotPlugin.parameterController) ? autopilotPlugin.parameterController : null
    readonly property var calibrationController: (autopilotPlugin && autopilotPlugin.calibrationController) ? autopilotPlugin.calibrationController : null
    readonly property var motorController: (autopilotPlugin && autopilotPlugin.motorController) ? autopilotPlugin.motorController : null
    readonly property var tuningController: (autopilotPlugin && autopilotPlugin.tuningController) ? autopilotPlugin.tuningController : null
    readonly property var onboardLogController: (autopilotPlugin && autopilotPlugin.onboardLogController) ? autopilotPlugin.onboardLogController : null
    readonly property var flasherController: (autopilotPlugin && autopilotPlugin.flasherController) ? autopilotPlugin.flasherController : null

    property string _selectedId: "summary"

    readonly property var _navItems: [
        {
            id: "summary",
            label: qsTr("Summary"),
            icon: "/qmlimages/VehicleSummaryIcon.png",
            source: "qrc:/qml/QGroundControl/AutoPilotPlugins/VEGA/VEGASummaryPage.qml"
        },
        {
            id: "flightOps",
            label: qsTr("Flight Ops"),
            icon: "/qmlimages/FlightModesComponentIcon.png",
            source: "qrc:/qml/QGroundControl/AutoPilotPlugins/VEGA/VEGAFlightOpsPage.qml"
        },
        {
            id: "intelligence",
            label: qsTr("Flight Intelligence"),
            icon: "/qmlimages/OnboardLogIcon.svg",
            source: "qrc:/qml/QGroundControl/AutoPilotPlugins/VEGA/VEGAFlightIntelligencePage.qml"
        },
        {
            id: "frame",
            label: qsTr("Frame"),
            icon: "/qmlimages/AirframeComponentIcon.png",
            source: "qrc:/qml/QGroundControl/AutoPilotPlugins/VEGA/VEGAFramePage.qml"
        },
        {
            id: "radio",
            label: qsTr("Radio"),
            icon: "/qmlimages/RadioComponentIcon.png",
            source: "qrc:/qml/QGroundControl/AutoPilotPlugins/VEGA/VEGARadioPage.qml"
        },
        {
            id: "flightModes",
            label: qsTr("Flight Modes"),
            icon: "/qmlimages/FlightModesComponentIcon.png",
            source: "qrc:/qml/QGroundControl/AutoPilotPlugins/VEGA/VEGAFlightModesPage.qml"
        },
        {
            id: "sensors",
            label: qsTr("Sensors"),
            icon: "/qmlimages/SensorsComponentIcon.png",
            source: "qrc:/qml/QGroundControl/AutoPilotPlugins/VEGA/VEGASensorsPage.qml"
        },
        {
            id: "power",
            label: qsTr("Power"),
            icon: "/qmlimages/PowerComponentIcon.png",
            source: "qrc:/qml/QGroundControl/AutoPilotPlugins/VEGA/VEGAPowerPage.qml"
        },
        {
            id: "motors",
            label: qsTr("Motors"),
            icon: "/qmlimages/MotorComponentIcon.svg",
            source: "qrc:/qml/QGroundControl/AutoPilotPlugins/VEGA/VEGAMotorsPage.qml"
        },
        {
            id: "safety",
            label: qsTr("Safety"),
            icon: "/qmlimages/SafetyComponentIcon.png",
            source: "qrc:/qml/QGroundControl/AutoPilotPlugins/VEGA/VEGASafetyPage.qml"
        },
        {
            id: "tuning",
            label: qsTr("Tuning"),
            icon: "/qmlimages/TuningComponentIcon.png",
            source: "qrc:/qml/QGroundControl/AutoPilotPlugins/VEGA/VEGATuningPage.qml"
        },
        {
            id: "parameters",
            label: qsTr("Parameters"),
            icon: "/qmlimages/subMenuButtonImage.png",
            source: "qrc:/qml/QGroundControl/AutoPilotPlugins/VEGA/VEGAParametersPage.qml"
        },
        {
            id: "firmware",
            label: qsTr("Firmware"),
            icon: "/qmlimages/FirmwareUpgradeIcon.png",
            source: "qrc:/qml/QGroundControl/AutoPilotPlugins/VEGA/VEGAFirmwarePage.qml"
        }
    ]

    function selectSection(navId) {
        for (let i = 0; i < _navItems.length; ++i) {
            if (_navItems[i].id === navId) {
                _selectPage(_navItems[i].id, _navItems[i].source)
                return
            }
        }
    }

    function _selectPage(navId, sourceUrl) {
        if (typeof mainWindow !== "undefined" && typeof mainWindow.allowViewSwitch === "function") {
            if (!mainWindow.allowViewSwitch()) {
                return
            }
        }
        _selectedId = navId
        pageLoader.setSource(sourceUrl, {
            activeVehicle: root.activeVehicle,
            capabilities: root.capabilities
        })
    }

    onCapabilitiesChanged: {
        if (pageLoader.item) {
            pageLoader.item.activeVehicle = root.activeVehicle
            pageLoader.item.capabilities = root.capabilities
        }
    }

    onTelemetryChanged: {
        if (pageLoader.item && ("telemetry" in pageLoader.item)) {
            pageLoader.item.telemetry = Qt.binding(function() { return root.telemetry })
        }
    }

    onParameterControllerChanged: {
        if (pageLoader.item && ("parameterController" in pageLoader.item)) {
            pageLoader.item.parameterController = root.parameterController
        }
    }

    Component.onCompleted: {
        _selectPage("summary", _navItems[0].source)
    }

    DeadMouseArea {
        anchors.fill: parent
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // Navigation rail mirrors the native Analyze view: same SubMenuButton
        // hover, selected, focus and click behaviour as standard QGC.
        QGCFlickable {
            id: navScroll
            objectName: "vegaConfig_navFlickable"
            Layout.fillHeight: true
            Layout.preferredWidth: ScreenTools.defaultFontPixelWidth * 27
            contentWidth: width
            contentHeight: navColumn.implicitHeight + ScreenTools.defaultFontPixelHeight
            flickableDirection: Flickable.VerticalFlick
            boundsBehavior: Flickable.StopAtBounds
            clip: true

            ColumnLayout {
                id: navColumn
                x: ScreenTools.defaultFontPixelWidth / 2
                y: ScreenTools.defaultFontPixelHeight / 2
                width: navScroll.width - ScreenTools.defaultFontPixelWidth
                spacing: ScreenTools.defaultFontPixelHeight / 2

                Repeater {
                    model: root._navItems

                    SubMenuButton {
                        required property var modelData
                        objectName: "vegaConfig_nav_" + modelData.id
                        Layout.fillWidth: true
                        text: modelData.label
                        imageResource: modelData.icon
                        checked: root._selectedId === modelData.id

                        onClicked: root._selectPage(modelData.id, modelData.source)
                    }
                }
            }
        }

        Rectangle {
            Layout.fillHeight: true
            implicitWidth: 1
            color: VEGATheme.borderSubtle
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: VEGATheme.bgPrimary
            clip: true

            Loader {
                id: pageLoader
                objectName: "vegaConfig_pageLoader"
                anchors.fill: parent

                onLoaded: {
                    if (item) {
                        item.activeVehicle = Qt.binding(function() { return root.activeVehicle })
                        item.capabilities = Qt.binding(function() { return root.capabilities })
                        if ("telemetry" in item) {
                            item.telemetry = Qt.binding(function() { return root.telemetry })
                        }
                        if ("parameterController" in item) {
                            item.parameterController = Qt.binding(function() { return root.parameterController })
                        }
                        if ("calibrationController" in item) {
                            item.calibrationController = Qt.binding(function() { return root.calibrationController })
                        }
                        if ("motorController" in item) {
                            item.motorController = Qt.binding(function() { return root.motorController })
                        }
                        if ("tuningController" in item) {
                            item.tuningController = Qt.binding(function() { return root.tuningController })
                        }
                        if ("onboardLogController" in item) {
                            item.onboardLogController = Qt.binding(function() { return root.onboardLogController })
                        }
                        if ("flasherController" in item) {
                            item.flasherController = Qt.binding(function() { return root.flasherController })
                        }
                        if (typeof item.navigateToSection === "function") {
                            item.navigateToSection.connect(root.selectSection)
                        }
                    }
                }
            }
        }
    }
}
