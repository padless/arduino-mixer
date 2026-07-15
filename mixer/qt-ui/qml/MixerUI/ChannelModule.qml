import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Effects
import MixerUI 1.0

Item {
    id: root
    property var channel
    property int channelIndex: 0
    property bool isPickerOpen: false

    implicitWidth: 112
    implicitHeight: 480

    Rectangle {
        id: shell
        anchors.fill: parent
        radius: Theme.radiusModule
        color: channel.monitoring ? "#142030" : Theme.modOuter
        border.color: channel.monitoring ? Theme.accent : "#242A36"
        border.width: 1
        antialiasing: true

        layer.enabled: true
        layer.effect: MultiEffect {
            shadowEnabled: true
            shadowColor: "#000000"
            shadowBlur: 1.0
            shadowOpacity: 0.55
            shadowVerticalOffset: 6
        }

        Rectangle {
            anchors.fill: parent
            anchors.margins: 2
            radius: Theme.radiusModule - 2
            color: Theme.modInner
            antialiasing: true

            gradient: Gradient {
                orientation: Gradient.Vertical
                GradientStop { position: 0.0; color: "#262C38" }
                GradientStop { position: 0.08; color: Theme.modInner }
                GradientStop { position: 1.0; color: Theme.modInner }
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 8

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 32
            radius: 6
            antialiasing: true
            gradient: Gradient {
                orientation: Gradient.Vertical
                GradientStop { position: 0.0; color: Theme.metalHi }
                GradientStop { position: 1.0; color: Theme.metalLo }
            }
            Text {
                anchors.centerIn: parent
                text: channel.label
                color: channel.monitoring ? Theme.accent : Theme.textPrimary
                font: Theme.fontLabel
                renderType: Text.QtRendering
            }

            Text {
                anchors.right: parent.right
                anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                visible: channel.monitoring
                text: "MON"
                color: Theme.accent
                font: Theme.fontSmall
                renderType: Text.QtRendering
            }
        }

        SourceCard {
            Layout.fillWidth: true
            title: channel.displayName
            iconSource: channel.iconSource
            bound: channel.bound
            onClicked: Mixer.openPicker(channelIndex)
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 10

            VUMeter {
                Layout.preferredWidth: 18
                Layout.fillHeight: true
                level: channel.meterLevel
                peak: channel.meterPeak
                active: channel.bound
            }

            Fader {
                Layout.fillWidth: true
                Layout.fillHeight: true
                modelVolume: channel.volume
                enabled: channel.bound
                monitoring: channel.monitoring
                monitorDim: channel.monitorDim
                onVolumeChanged: (v) => Mixer.setChannelVolume(channelIndex, v)
            }
        }

        MixerButton {
            Layout.fillWidth: true
            text: Mixer.assignTarget === channelIndex ? "Press hardware slider..." :
                  (channel.physicalSlider >= 0 ? ("Slider " + (channel.physicalSlider + 1)) : "Assign")
            active: Mixer.assignTarget === channelIndex
            onClicked: Mixer.startAssign(channelIndex)
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 30
            radius: 6
            color: channel.monitoring ? "#142030"
                : (channel.monitorDim ? "#281818"
                : (channel.muteIndication ? Theme.muteOn : Theme.muteOff))
            border.color: channel.monitoring ? Theme.accent
                : (channel.monitorDim ? "#703030"
                : (channel.muteIndication ? "#FF6060" : "#242A36"))
            antialiasing: true

            layer.enabled: channel.muteIndication
            layer.effect: MultiEffect {
                shadowEnabled: channel.muteIndication
                shadowColor: "#FF4040"
                shadowBlur: 0.7
                shadowOpacity: 0.45
            }

            RowLayout {
                anchors.fill: parent
                anchors.margins: 8
                spacing: 8

                LedLamp {
                    ledState: channel.displayLed
                    lampSize: 9
                }

                Text {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: channel.muteLabel
                    color: channel.monitoring ? Theme.accent
                        : (channel.monitorDim ? "#FFB0B0"
                        : (channel.muteIndication ? "#FFE6E6" : Theme.textDim))
                    font: Theme.fontSmall
                    renderType: Text.QtRendering
                }
            }

            MouseArea {
                anchors.fill: parent
                enabled: channel.bound
                onClicked: Mixer.toggleChannelMute(channelIndex)
            }
        }
    }

    Popup {
        id: picker
        x: 8
        y: 72
        width: root.width - 16
        height: Math.min(360, 40 + Mixer.sessions.items.length * 40)
        visible: isPickerOpen
        modal: false
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        onClosed: if (isPickerOpen) Mixer.openPicker(channelIndex)

        background: Rectangle {
            radius: 8
            color: "#0F131B"
            border.color: Theme.accentGlow
            antialiasing: true
            layer.enabled: true
            layer.effect: MultiEffect {
                shadowEnabled: true
                shadowBlur: 1.2
                shadowOpacity: 0.6
                shadowVerticalOffset: 8
            }
        }

        contentItem: ListView {
            clip: true
            model: Mixer.sessions.items
            delegate: ItemDelegate {
                required property int index
                required property var modelData
                width: ListView.view.width
                height: 40
                padding: 6

                contentItem: RowLayout {
                    spacing: 10

                    Item {
                        Layout.preferredWidth: 24
                        Layout.preferredHeight: 24

                        Image {
                            anchors.fill: parent
                            source: modelData.icon || ""
                            fillMode: Image.PreserveAspectFit
                            smooth: true
                            mipmap: true
                            visible: (modelData.icon || "").length > 0
                        }

                        Text {
                            anchors.centerIn: parent
                            visible: (modelData.icon || "").length === 0
                            text: modelData.title ? modelData.title.charAt(0).toUpperCase() : "?"
                            color: Theme.textDim
                            font: Theme.fontSmall
                            renderType: Text.QtRendering
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        text: modelData.title
                        color: Theme.textPrimary
                        font: Theme.fontBody
                        elide: Text.ElideRight
                        renderType: Text.QtRendering
                    }
                }

                background: Rectangle {
                    color: parent.hovered ? "#182028" : "transparent"
                    radius: 6
                }
                onClicked: Mixer.selectSession(channelIndex, index)
            }
        }
    }
}
