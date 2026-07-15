pragma Singleton
import QtQuick

QtObject {
    readonly property color bgTop: "#141923"
    readonly property color bgMid: "#0F131B"
    readonly property color bgBottom: "#090B11"
    readonly property color modOuter: "#171C25"
    readonly property color modInner: "#10151D"
    readonly property color modMaster: "#1A1626"
    readonly property color metalHi: "#303846"
    readonly property color metalLo: "#161A22"
    readonly property color textPrimary: "#E8EBF2"
    readonly property color textDim: "#6C7484"
    readonly property color textMuted: "#484E5C"
    readonly property color accent: "#00C8FF"
    readonly property color accentGlow: "#008CB4"
    readonly property color accentPurple: "#8B5CF6"
    readonly property color meterGreen: "#22C55E"
    readonly property color meterYellow: "#EAB308"
    readonly property color meterOrange: "#F97316"
    readonly property color meterRed: "#EF4444"
    readonly property color faderCap: "#00C8FF"
    readonly property color faderCapHi: "#78E6FF"
    readonly property color masterCap: "#8B5CF6"
    readonly property color muteOn: "#B42026"
    readonly property color muteOff: "#0E1016"
    readonly property int radiusModule: 12
    readonly property int radiusControl: 8
    readonly property font fontBrand: Qt.font({ family: "Segoe UI", pixelSize: 20, weight: Font.DemiBold })
    readonly property font fontLabel: Qt.font({ family: "Segoe UI", pixelSize: 13, weight: Font.Bold })
    readonly property font fontBody: Qt.font({ family: "Segoe UI", pixelSize: 13 })
    readonly property font fontSmall: Qt.font({ family: "Segoe UI", pixelSize: 12 })
}
