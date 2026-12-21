import QtQuick
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls

/// Semantic status indicator with dot + label (green/amber/red/blue/grey).
RowLayout {
    id: root

    property int capabilityState: VEGACapabilityModel.Unknown
    property string labelOverride: ""
    property color colorOverride: "transparent"

    readonly property color _effectiveColor: colorOverride.a > 0 ? colorOverride : VEGATheme.stateColor(root.capabilityState)
    readonly property string _labelText: root.labelOverride !== "" ? root.labelOverride : VEGATheme.stateLabel(root.capabilityState)

    spacing: Math.max(4, Math.round(ScreenTools.defaultFontPixelWidth * 0.45))

    Rectangle {
        Layout.alignment: Qt.AlignVCenter
        implicitWidth: Math.max(6, Math.round(ScreenTools.defaultFontPixelHeight * 0.42))
        implicitHeight: implicitWidth
        radius: implicitWidth * 0.5
        color: root._effectiveColor
    }

    readonly property string text: root._labelText

    QGCLabel {
        Layout.alignment: Qt.AlignVCenter
        text: root._labelText
        color: root._effectiveColor
        font.pointSize: ScreenTools.smallFontPointSize
        font.bold: true
        wrapMode: Text.WordWrap
    }
}
