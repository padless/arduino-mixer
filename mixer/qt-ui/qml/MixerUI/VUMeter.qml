import QtQuick
import QtQuick.Controls
import MixerUI 1.0

Item {
    id: root
    property real level: 0
    property real peak: 0
    property bool active: true
    property bool isMaster: false
    property int segmentCount: 48

    width: 18
    implicitHeight: 200

    function segColorFor(pos) {
        if (pos >= 0.92) return Theme.meterRed
        if (pos >= 0.78) return Theme.meterOrange
        if (pos >= 0.58) return Theme.meterYellow
        return isMaster ? "#55D972" : Theme.meterGreen
    }

    Rectangle {
        anchors.fill: parent
        radius: 4
        color: "#040508"
        border.color: "#0A0C10"
        border.width: 1
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: 2
        radius: 3
        color: "#030407"
    }

    Item {
        id: segHost
        anchors.fill: parent
        anchors.margins: 3

        Repeater {
            id: segRepeater
            model: root.segmentCount

            delegate: Rectangle {
                id: seg
                required property int index

                readonly property real pos: root.segmentCount > 1
                    ? 1.0 - (index / (root.segmentCount - 1))
                    : 0
                readonly property int litCount: Math.round(root.level * root.segmentCount)
                readonly property bool lit: (root.segmentCount - 1 - index) < litCount
                readonly property bool isPeak: Math.abs((root.segmentCount - 1 - index)
                    - Math.round(root.peak * root.segmentCount)) < 1 && root.peak > 0.02
                readonly property color segColor: root.segColorFor(pos)

                width: segHost.width
                height: Math.max(2, (segHost.height - (root.segmentCount - 1)) / root.segmentCount)
                x: 0
                y: index * (height + 1)
                radius: 1
                antialiasing: true

                color: isPeak ? "#FFFFFF" : (lit ? segColor : "#0A0C12")
                opacity: lit ? 1.0 : 0.85
            }
        }
    }
}
