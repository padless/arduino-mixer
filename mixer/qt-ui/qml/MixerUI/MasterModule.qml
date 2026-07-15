import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Effects
import MixerUI 1.0

Item {
    id: root
    property var master

    implicitWidth: 128
    implicitHeight: 480

    Rectangle {
        id: shell
        anchors.fill: parent
        radius: Theme.radiusModule
        color: Theme.modMaster
        border.color: Theme.accentPurple
        border.width: 1
        antialiasing: true

        layer.enabled: true
        layer.effect: MultiEffect {
            shadowEnabled: true
            shadowColor: Theme.accentPurple
            shadowBlur: 1.1
            shadowOpacity: 0.35
            shadowVerticalOffset: 6
        }

        Rectangle {
            anchors.fill: parent
            anchors.margins: 2
            radius: Theme.radiusModule - 2
            color: "#14101E"
            gradient: Gradient {
                orientation: Gradient.Vertical
                GradientStop { position: 0.0; color: "#2A2040" }
                GradientStop { position: 0.08; color: "#14101E" }
                GradientStop { position: 1.0; color: "#14101E" }
            }
            antialiasing: true
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 10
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
                text: "MASTER"
                color: Theme.accentPurple
                font: Theme.fontLabel
                renderType: Text.QtRendering
            }
        }

        Item { Layout.preferredHeight: 42 }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 10

            VUMeter {
                Layout.preferredWidth: 18
                Layout.fillHeight: true
                level: master.meterLevel
                peak: master.meterPeak
                active: true
                isMaster: true
            }

            Fader {
                Layout.fillWidth: true
                Layout.fillHeight: true
                modelVolume: master.volume
                enabled: true
                isMaster: true
                onVolumeChanged: (v) => Mixer.setMasterVolume(0, v)
            }
        }

        MixerButton {
            Layout.fillWidth: true
            text: Mixer.assignTarget === 6 ? "Press hardware slider..." :
                  (master.physicalSlider >= 0 ? ("Slider " + (master.physicalSlider + 1)) : "Assign")
            accent: true
            active: Mixer.assignTarget === 6
            onClicked: Mixer.startAssign(6)
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 30
            radius: 6
            color: (master.muted && !Mixer.monitoringActive) ? Theme.muteOn : Theme.muteOff
            border.color: (master.muted && !Mixer.monitoringActive) ? "#FF6060" : "#242A36"
            antialiasing: true

            RowLayout {
                anchors.fill: parent
                anchors.margins: 8
                spacing: 8

                LedLamp {
                    ledState: Mixer.monitoringActive ? 2 : master.displayLed
                    lampSize: 9
                }

                Text {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: (master.muted && !Mixer.monitoringActive) ? "MUTED" : "MUTE"
                    color: (master.muted && !Mixer.monitoringActive) ? "#FFE6E6" : Theme.textDim
                    font: Theme.fontSmall
                    renderType: Text.QtRendering
                }
            }

            MouseArea {
                anchors.fill: parent
                onClicked: Mixer.toggleMasterMute(0)
            }
        }
    }
}
