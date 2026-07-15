import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import MixerUI 1.0

Item {
    id: root
    property real modelVolume: 0.75
    property bool enabled: true
    property bool isMaster: false
    property bool monitoring: false
    property bool monitorDim: false
    property color capColor: isMaster ? Theme.masterCap : Theme.faderCap
    property color capHi: isMaster ? "#C8AAFF" : Theme.faderCapHi

    implicitWidth: 56
    implicitHeight: 220

    signal volumeChanged(real v)

    readonly property real displayVolume: dragArea.pressed ? dragArea.dragVolume : modelVolume

    Rectangle {
        id: track
        anchors.fill: parent
        radius: 8
        color: "#06080C"
        border.color: root.monitoring ? Theme.accent
            : (root.monitorDim ? "#703030" : "#10141C")
        border.width: root.monitoring ? 2 : 1
        antialiasing: true

        layer.enabled: root.monitoring
        layer.effect: MultiEffect {
            shadowEnabled: root.monitoring
            shadowColor: Theme.accent
            shadowBlur: 1.1
            shadowOpacity: 0.55
            shadowVerticalOffset: 0
        }

        gradient: Gradient {
            orientation: Gradient.Vertical
            GradientStop { position: 0.0; color: "#080A0E" }
            GradientStop { position: 0.5; color: "#030407" }
            GradientStop { position: 1.0; color: "#0A0E14" }
        }

        Rectangle {
            anchors.fill: parent
            anchors.margins: 3
            radius: 6
            color: "#020305"
            border.color: "#000000"
            border.width: 1
        }

        Repeater {
            model: 11
            delegate: Rectangle {
                required property int index
                width: track.width - 14
                height: 1
                x: 7
                y: 7 + index * ((track.height - 14) / 10)
                color: index % 5 === 0 ? "#28303E" : "#181C26"
                opacity: 0.9
            }
        }
    }

    Rectangle {
        anchors.fill: track
        radius: 8
        color: Theme.accent
        opacity: monitorPulse.opacity
        visible: root.monitoring
        z: 1

        SequentialAnimation on opacity {
            id: monitorPulse
            running: root.monitoring
            loops: Animation.Infinite
            NumberAnimation { from: 0.08; to: 0.22; duration: 700; easing.type: Easing.InOutSine }
            NumberAnimation { from: 0.22; to: 0.08; duration: 700; easing.type: Easing.InOutSine }
        }
    }

    Rectangle {
        anchors.fill: track
        radius: 8
        color: Theme.muteOn
        opacity: dimPulse.opacity
        visible: root.monitorDim
        z: 1

        SequentialAnimation on opacity {
            id: dimPulse
            running: root.monitorDim
            loops: Animation.Infinite
            NumberAnimation { from: 0.0; to: 0.16; duration: 120; easing.type: Easing.Linear }
            NumberAnimation { from: 0.16; to: 0.0; duration: 120; easing.type: Easing.Linear }
        }
    }

    Rectangle {
        id: cap
        z: 2
        width: track.width - 6
        height: 26
        x: 3
        y: 3 + (1.0 - root.displayVolume) * (track.height - cap.height - 6)
        radius: 6
        antialiasing: true
        visible: root.enabled

        gradient: Gradient {
            orientation: Gradient.Vertical
            GradientStop { position: 0.0; color: Qt.lighter(root.capHi, 1.08) }
            GradientStop { position: 0.45; color: root.capColor }
            GradientStop { position: 1.0; color: Qt.darker(root.capColor, 1.25) }
        }

        Rectangle {
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: 2
            radius: 1
            color: Qt.rgba(1, 1, 1, 0.22)
        }

        layer.enabled: true
        layer.effect: MultiEffect {
            shadowEnabled: true
            shadowColor: "#000000"
            shadowBlur: 0.6
            shadowOpacity: 0.65
            shadowVerticalOffset: 3
        }

        Behavior on y {
            enabled: !dragArea.pressed
            NumberAnimation { duration: 60; easing.type: Easing.OutQuad }
        }
    }

    Column {
        z: 2
        anchors.left: track.right
        anchors.leftMargin: 4
        anchors.top: track.top
        anchors.bottom: track.bottom
        width: 22
        spacing: 0

        Repeater {
            model: [
                { label: "0" },
                { label: "-10" },
                { label: "-20" },
                { label: "-40" },
                { label: "-60" }
            ]
            delegate: Item {
                required property var modelData
                width: parent.width
                height: parent.height / 5
                Text {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    text: modelData.label
                    color: Theme.textMuted
                    font: Theme.fontSmall
                    renderType: Text.QtRendering
                    antialiasing: true
                }
            }
        }
    }

    MouseArea {
        id: dragArea
        z: 3
        anchors.fill: track
        enabled: root.enabled
        preventStealing: true
        property real dragVolume: root.modelVolume

        onPressed: (mouse) => update(mouse.y)
        onPositionChanged: (mouse) => { if (pressed) update(mouse.y) }

        function update(my) {
            var range = track.height - cap.height - 6
            if (range <= 0)
                return
            var rel = 1.0 - ((my - 3) / range)
            rel = Math.max(0, Math.min(1, rel))
            dragVolume = rel
            root.volumeChanged(rel)
        }
    }

    Text {
        z: 2
        anchors.centerIn: track
        visible: !root.enabled
        text: "—"
        color: Theme.textMuted
        font: Theme.fontBody
        renderType: Text.QtRendering
    }
}
