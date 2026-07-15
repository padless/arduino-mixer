import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Effects
import MixerUI 1.0

Rectangle {
    id: root
    property string title: "Select source"
    property bool bound: false
    property string iconSource: ""
    property bool hovered: false

    signal clicked()

    height: 42
    radius: Theme.radiusControl
    color: hovered ? "#182028" : "#0E121A"
    border.color: bound ? "#242A36" : "#1E2430"
    border.width: 1
    antialiasing: true

    layer.enabled: hovered
    layer.effect: MultiEffect {
        shadowEnabled: hovered
        shadowColor: Theme.accentGlow
        shadowBlur: 0.5
        shadowOpacity: 0.35
    }

    RowLayout {
        anchors.fill: parent
        anchors.margins: 10
        spacing: 10

        Item {
            Layout.preferredWidth: 28
            Layout.preferredHeight: 28

            Rectangle {
                anchors.fill: parent
                radius: 6
                color: "#181C26"
                visible: !root.bound || root.iconSource.length === 0
            }

            Image {
                anchors.fill: parent
                source: root.iconSource
                fillMode: Image.PreserveAspectFit
                smooth: true
                mipmap: true
                visible: root.bound && root.iconSource.length > 0
            }

            Text {
                anchors.centerIn: parent
                visible: !root.bound || root.iconSource.length === 0
                text: bound ? title.charAt(0).toUpperCase() : "?"
                color: Theme.textDim
                font: Theme.fontLabel
                renderType: Text.QtRendering
            }
        }

        Text {
            Layout.fillWidth: true
            text: title
            color: bound ? Theme.textPrimary : Theme.textDim
            font: Theme.fontLabel
            elide: Text.ElideRight
            renderType: Text.QtRendering
            antialiasing: true
        }

        Text {
            text: "▾"
            color: Theme.textMuted
            font: Theme.fontSmall
        }
    }

    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        onEntered: root.hovered = true
        onExited: root.hovered = false
        onClicked: root.clicked()
    }
}
