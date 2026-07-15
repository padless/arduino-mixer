import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import MixerUI 1.0

Rectangle {
    id: root
    property string text: ""
    property bool accent: false
    property bool active: false
    property bool danger: false

    signal clicked()

    height: 28
    radius: 6
    color: {
        if (danger && active) return Theme.muteOn
        if (active) return accent ? "#102030" : "#101820"
        return "#12161E"
    }
    border.color: active ? (accent ? Theme.accentPurple : Theme.accent) : "#242A36"
    border.width: active ? 1 : 1
    antialiasing: true

    layer.enabled: active
    layer.effect: MultiEffect {
        shadowEnabled: active
        shadowColor: accent ? Theme.accentPurple : Theme.accentGlow
        shadowBlur: 0.55
        shadowOpacity: 0.4
    }

    Text {
        anchors.centerIn: parent
        text: root.text
        color: active ? Theme.textPrimary : Theme.textMuted
        font: Theme.fontSmall
        renderType: Text.QtRendering
    }

    MouseArea {
        anchors.fill: parent
        onClicked: root.clicked()
    }
}
