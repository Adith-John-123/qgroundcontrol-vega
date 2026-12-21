pragma Singleton

import QtQuick

import QGroundControl
import QGroundControl.Controls

/// VEGA design tokens anchored to QGC's native palette.
/// Semantic status colors: green (healthy), amber (warning), red (fault),
/// blue (informational), grey (unavailable / unsupported).
QtObject {
    id: root

    readonly property QGCPalette palette: QGCPalette {
        colorGroupEnabled: true
    }

    // Surfaces
    readonly property color bgPrimary: palette.window
    readonly property color bgSecondary: palette.windowPanel
    readonly property color bgElevated: palette.windowCard
    readonly property color bgCardHeader: palette.windowInset
    readonly property color bgInset: palette.windowInset
    readonly property color borderSubtle: palette.borderSubtle
    readonly property color borderDivider: palette.borderSubtle

    // Typographic hierarchy
    readonly property color textPrimary: palette.textPrimary
    readonly property color textSecondary: palette.textSecondary
    readonly property color muted: Qt.rgba(palette.textSecondary.r, palette.textSecondary.g, palette.textSecondary.b, 0.8)

    // Semantic status colours (aerospace hierarchy)
    readonly property color statusHealthy: palette.colorGreen
    readonly property color statusWarning: palette.warningIndicator
    readonly property color statusFault: palette.errorText
    readonly property color statusInfo: palette.accent
    readonly property color statusNeutral: muted

    // QGC accent blue for selection, focus and emphasis
    readonly property color accent: palette.accent
    readonly property color accentSubtle: palette.accentSubtle
    readonly property color selectionSubtle: palette.accentSubtle
    readonly property color warningText: palette.warningText
    readonly property color errorText: palette.errorText
    readonly property color warningIndicator: palette.warningIndicator
    readonly property color indicatorText: palette.indicatorText
    readonly property color badgePassFg: statusHealthy
    readonly property color badgeFailFg: statusFault

    // Consistent layout and spacing tokens
    readonly property real pageMarginH: Math.round(ScreenTools.defaultFontPixelWidth * 1.6)
    readonly property real pageMarginV: Math.round(ScreenTools.defaultFontPixelHeight * 0.95)
    readonly property real sectionSpacing: Math.round(ScreenTools.defaultFontPixelHeight * 0.9)
    readonly property real cardPadding: Math.round(ScreenTools.defaultFontPixelWidth * 1.15)
    readonly property real cardHeaderPaddingV: Math.round(ScreenTools.defaultFontPixelHeight * 0.55)
    readonly property real cardBodySpacing: Math.round(ScreenTools.defaultFontPixelHeight * 0.45)
    readonly property real rowPaddingV: Math.round(ScreenTools.defaultFontPixelHeight * 0.38)
    readonly property real rowSpacing: Math.round(ScreenTools.defaultFontPixelHeight * 0.12)
    readonly property real gridGap: Math.round(ScreenTools.defaultFontPixelWidth * 1.1)
    readonly property real controlGap: Math.round(ScreenTools.defaultFontPixelWidth * 0.85)
    readonly property real keyColumnWidth: Math.round(ScreenTools.defaultFontPixelWidth * 22)
    readonly property real formLabelWidth: Math.round(ScreenTools.defaultFontPixelWidth * 16)
    readonly property real twoColBreakpoint: Math.round(ScreenTools.defaultFontPixelWidth * 124)
    readonly property real subgridBreakpoint: Math.round(ScreenTools.defaultFontPixelWidth * 74)

    function stateColor(state) {
        switch (state) {
        case VEGACapabilityModel.Available:
        case VEGACapabilityModel.Connected:
            return root.statusHealthy
        case VEGACapabilityModel.Supported:
            return root.statusInfo
        case VEGACapabilityModel.NotYetVerified:
            return root.statusWarning
        case VEGACapabilityModel.Unsupported:
        case VEGACapabilityModel.NotDetected:
        case VEGACapabilityModel.Unknown:
        default:
            return root.statusNeutral
        }
    }

    function stateLabel(state) {
        switch (state) {
        case VEGACapabilityModel.Available:
            return qsTr("Available")
        case VEGACapabilityModel.Connected:
            return qsTr("Connected")
        case VEGACapabilityModel.Supported:
            return qsTr("Supported")
        case VEGACapabilityModel.Unsupported:
            return qsTr("Unsupported")
        case VEGACapabilityModel.NotDetected:
            return qsTr("Not detected")
        case VEGACapabilityModel.NotYetVerified:
            return qsTr("Not yet verified")
        case VEGACapabilityModel.Unknown:
        default:
            return qsTr("Unknown")
        }
    }
}
