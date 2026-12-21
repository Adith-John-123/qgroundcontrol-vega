import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

import QGroundControl
import QGroundControl.FactControls
import QGroundControl.Controls

AnalyzePage {
    id:                 vibrationPage
    pageComponent:      pageComponent
    pageDescription:    qsTr("Analyze vibration associated with your vehicle.")
    allowPopout:        true

    property var    _activeVehicle: QGroundControl.multiVehicleManager.activeVehicle ? QGroundControl.multiVehicleManager.activeVehicle : QGroundControl.multiVehicleManager.offlineEditingVehicle
    property real   _xValue:        _activeVehicle ? _activeVehicle.vibration.xAxis.rawValue : NaN
    property real   _yValue:        _activeVehicle ? _activeVehicle.vibration.yAxis.rawValue : NaN
    property real   _zValue:        _activeVehicle ? _activeVehicle.vibration.zAxis.rawValue : NaN
    property bool   _available:     _activeVehicle !== null && isFinite(_xValue) && isFinite(_yValue) && isFinite(_zValue)
    property real   _margins:       ScreenTools.defaultFontPixelWidth / 2
    property real   _barWidth:      ScreenTools.defaultFontPixelWidth * 7
    property real   _barHeight:     ScreenTools.defaultFontPixelHeight * 10

    readonly property real _barMinimum:     0.0
    readonly property real _barMaximum:     90.0
    readonly property real _barBadValue:    60.0
    readonly property real _barMidValue:    30.0

    QGCPalette { id:qgcPal; colorGroupEnabled: true }

    Component {
        id: pageComponent

        Item {
            width:  childrenRect.width
            height: childrenRect.height

            RowLayout {
                id:         barRow
                spacing:    ScreenTools.defaultFontPixelWidth * 2

                ColumnLayout {
                    Rectangle {
                        id:                 xBar
                        height:             _barHeight
                        width:              _barWidth
                        Layout.alignment:   Qt.AlignHCenter
                        color:              "transparent"
                        border.width:       1
                        border.color:       qgcPal.textPrimary

                        Rectangle {
                            anchors.bottom: parent.bottom
                            width:          parent.width
                            height:         isFinite(_xValue) ? parent.height * (Math.max(0, Math.min(_barMaximum, _xValue) - _barMinimum) / (_barMaximum - _barMinimum)) : 0
                            color:          qgcPal.textPrimary
                        }

                        // Max vibe indication line at 60
                        Rectangle {
                            anchors.topMargin:      parent.height * (1.0 - ((_barBadValue - _barMinimum) / (_barMaximum - _barMinimum)))
                            anchors.top:            parent.top
                            anchors.left:           parent.left
                            anchors.right:          parent.right
                            width:                  parent.width
                            height:                 1
                            color:                  "red"
                        }

                        // Mid vibe indication line at 30
                        Rectangle {
                            anchors.topMargin:      parent.height * (1.0 - ((_barMidValue - _barMinimum) / (_barMaximum - _barMinimum)))
                            anchors.top:            parent.top
                            anchors.left:           parent.left
                            anchors.right:          parent.right
                            width:                  parent.width
                            height:                 1
                            color:                  "red"
                        }
                    }

                    QGCLabel {
                        Layout.alignment:   Qt.AlignHCenter
                        text:               qsTr("X (%1)").arg(isFinite(_xValue) ? _xValue.toFixed(1) : qsTr("--"))
                    }
                }

                ColumnLayout {
                    Rectangle {
                        height:             _barHeight
                        width:              _barWidth
                        Layout.alignment:   Qt.AlignHCenter
                        color:              "transparent"
                        border.width:       1
                        border.color:       qgcPal.textPrimary

                        Rectangle {
                            anchors.bottom: parent.bottom
                            width:          parent.width
                            height:         isFinite(_yValue) ? parent.height * (Math.max(0, Math.min(_barMaximum, _yValue) - _barMinimum) / (_barMaximum - _barMinimum)) : 0
                            color:          qgcPal.textPrimary
                        }

                        // Max vibe indication line at 60
                        Rectangle {
                            anchors.topMargin:      parent.height * (1.0 - ((_barBadValue - _barMinimum) / (_barMaximum - _barMinimum)))
                            anchors.top:            parent.top
                            anchors.left:           parent.left
                            anchors.right:          parent.right
                            width:                  parent.width
                            height:                 1
                            color:                  "red"
                        }

                        // Mid vibe indication line at 30
                        Rectangle {
                            anchors.topMargin:      parent.height * (1.0 - ((_barMidValue - _barMinimum) / (_barMaximum - _barMinimum)))
                            anchors.top:            parent.top
                            anchors.left:           parent.left
                            anchors.right:          parent.right
                            width:                  parent.width
                            height:                 1
                            color:                  "red"
                        }
                    }

                    QGCLabel {
                        Layout.alignment:   Qt.AlignHCenter
                        text:               qsTr("Y (%1)").arg(isFinite(_yValue) ? _yValue.toFixed(1) : qsTr("--"))
                    }
                }

                ColumnLayout {
                    Rectangle {
                        height:             _barHeight
                        width:              _barWidth
                        Layout.alignment:   Qt.AlignHCenter
                        color:              "transparent"
                        border.width:       1
                        border.color:       qgcPal.textPrimary

                        Rectangle {
                            anchors.bottom: parent.bottom
                            width:          parent.width
                            height:         isFinite(_zValue) ? parent.height * (Math.max(0, Math.min(_barMaximum, _zValue) - _barMinimum) / (_barMaximum - _barMinimum)) : 0
                            color:          qgcPal.textPrimary
                        }

                        // Max vibe indication line at 60
                        Rectangle {
                            anchors.topMargin:      parent.height * (1.0 - ((_barBadValue - _barMinimum) / (_barMaximum - _barMinimum)))
                            anchors.top:            parent.top
                            anchors.left:           parent.left
                            anchors.right:          parent.right
                            width:                  parent.width
                            height:                 1
                            color:                  "red"
                        }

                        // Mid vibe indication line at 30
                        Rectangle {
                            anchors.topMargin:      parent.height * (1.0 - ((_barMidValue - _barMinimum) / (_barMaximum - _barMinimum)))
                            anchors.top:            parent.top
                            anchors.left:           parent.left
                            anchors.right:          parent.right
                            width:                  parent.width
                            height:                 1
                            color:                  "red"
                        }
                    }

                    QGCLabel {
                        Layout.alignment:   Qt.AlignHCenter
                        text:               qsTr("Z (%1)").arg(isFinite(_zValue) ? _zValue.toFixed(1) : qsTr("--"))
                    }
                }
            }

            Column {
                anchors.margins:    ScreenTools.defaultFontPixelWidth
                anchors.left:       barRow.right

                QGCLabel {
                    text: qsTr("Clip count")
                }

                QGCLabel {
                    text: qsTr("Accel 1: %1").arg(_activeVehicle ? _activeVehicle.vibration.clipCount1.rawValue : 0)
                }

                QGCLabel {
                    text: qsTr("Accel 2: %1").arg(_activeVehicle ? _activeVehicle.vibration.clipCount2.rawValue : 0)
                }

                QGCLabel {
                    text: qsTr("Accel 3: %1").arg(_activeVehicle ? _activeVehicle.vibration.clipCount3.rawValue : 0)
                }
            }

            Rectangle {
                anchors.fill:   parent
                color:          qgcPal.window
                opacity:        0.75
                visible:        !_available

                QGCLabel {
                    anchors.fill:           parent
                    horizontalAlignment:    Text.AlignHCenter
                    verticalAlignment:      Text.AlignVCenter
                    text:                   qsTr("Not Available")
                }
            }
        }
    }
}
