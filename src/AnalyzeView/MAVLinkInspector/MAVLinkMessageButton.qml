import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls

Button {
    id:             control
    autoExclusive:  true
    hoverEnabled:   true
    clip:           true
    padding:        0
    leftPadding:    ScreenTools.defaultFontPixelWidth * 0.75
    rightPadding:   ScreenTools.defaultFontPixelWidth * 0.75
    topPadding:     ScreenTools.defaultFontPixelHeight * 0.25
    bottomPadding:  ScreenTools.defaultFontPixelHeight * 0.25
    implicitHeight: Math.round(ScreenTools.isMobile
                               ? ScreenTools.defaultFontPixelHeight * 2.1
                               : ScreenTools.defaultFontPixelHeight * 1.55)

    property double messageHz:      0
    property int    compID:         0
    property real   compIDWidth:    ScreenTools.defaultFontPixelWidth * 4.5
    property real   hzWidth:        ScreenTools.defaultFontPixelWidth * 6.5
    property bool   fieldPlotted:   false

    QGCPalette { id: qgcPal; colorGroupEnabled: control.enabled }

    background: Rectangle {
        color:  control.checked
                ? qgcPal.accent
                : (control.hovered ? qgcPal.windowCard : qgcPal.windowPanel)
        radius: ScreenTools.defaultBorderRadius * 0.5
        border.width: control.checked ? 0 : 1
        border.color: control.hovered ? qgcPal.borderSubtle : "transparent"
    }

    contentItem: RowLayout {
        spacing: ScreenTools.defaultFontPixelWidth * 0.75

        QGCLabel {
            text:                   String(control.compID)
            color:                  control.checked ? qgcPal.accentText : qgcPal.textSecondary
            font.family:            ScreenTools.fixedFontFamily
            font.pointSize:         ScreenTools.smallFontPointSize
            horizontalAlignment:    Text.AlignRight
            verticalAlignment:      Text.AlignVCenter
            elide:                  Text.ElideRight
            Layout.preferredWidth:  control.compIDWidth
            Layout.minimumWidth:    control.compIDWidth
            Layout.maximumWidth:    control.compIDWidth
            Layout.alignment:       Qt.AlignVCenter
        }

        QGCLabel {
            text:                   control.text
            color:                  control.checked ? qgcPal.accentText : qgcPal.textPrimary
            font.bold:              control.checked
            verticalAlignment:      Text.AlignVCenter
            elide:                  Text.ElideRight
            Layout.fillWidth:       true
            Layout.minimumWidth:    0
            Layout.alignment:       Qt.AlignVCenter
        }

        QGCLabel {
            text:                   control.messageHz.toFixed(1) + qsTr("Hz")
            color:                  control.checked ? qgcPal.accentText : qgcPal.textSecondary
            font.family:            ScreenTools.fixedFontFamily
            font.pointSize:         ScreenTools.smallFontPointSize
            horizontalAlignment:    Text.AlignRight
            verticalAlignment:      Text.AlignVCenter
            elide:                  Text.ElideRight
            Layout.preferredWidth:  control.hzWidth
            Layout.minimumWidth:    control.hzWidth
            Layout.maximumWidth:    control.hzWidth
            Layout.alignment:       Qt.AlignVCenter
        }
    }
}
