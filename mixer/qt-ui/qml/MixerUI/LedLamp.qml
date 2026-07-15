import QtQuick
import QtQuick.Effects
import MixerUI 1.0

Item {
    id: root
    property int ledState: 0
    property real lampSize: 10

    width: lampSize + 8
    height: lampSize + 8

    function ledColor(state) {
        switch (state) {
        case 1: return Theme.meterOrange
        case 2: return Theme.meterGreen
        case 3: return Theme.muteOn
        case 4: return Theme.accent
        case 5: return "#321212"
        case 6: return Theme.accentPurple
        case 7: return "#50A0FF"
        default: return "#282C36"
        }
    }

    readonly property color color: ledColor(ledState)

    Rectangle {
        anchors.centerIn: parent
        width: root.lampSize + 10
        height: root.lampSize + 10
        radius: width / 2
        color: root.color
        opacity: root.ledState === 0 ? 0.25 : 0.18
        visible: root.ledState !== 0
    }

    Rectangle {
        id: core
        anchors.centerIn: parent
        width: root.lampSize
        height: root.lampSize
        radius: width / 2
        antialiasing: true
        gradient: Gradient {
            GradientStop { position: 0.0; color: Qt.lighter(root.color, 1.35) }
            GradientStop { position: 1.0; color: Qt.darker(root.color, 1.15) }
        }
    }

    layer.enabled: root.ledState !== 0
    layer.effect: MultiEffect {
        shadowEnabled: true
        shadowColor: root.color
        shadowBlur: 0.8
        shadowOpacity: 0.55
        shadowHorizontalOffset: 0
        shadowVerticalOffset: 0
    }
}
