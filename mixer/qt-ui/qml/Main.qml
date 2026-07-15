import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import QtQuick.Effects
import MixerUI 1.0

Window {
    id: window
    width: 1320
    height: 700
    minimumWidth: 1100
    minimumHeight: 620
    visible: true
    title: "Arduino Mixer v" + Mixer.version
    color: Theme.bgMid

    onFrameSwapped: Mixer.frameRendered()

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            orientation: Gradient.Vertical
            GradientStop { position: 0.0; color: Theme.bgTop }
            GradientStop { position: 0.45; color: Theme.bgMid }
            GradientStop { position: 1.0; color: Theme.bgBottom }
        }

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width * 0.72
            height: parent.height * 0.75
            radius: width / 2
            color: "#101820"
            opacity: 0.35
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 68
                gradient: Gradient {
                    orientation: Gradient.Vertical
                    GradientStop { position: 0.0; color: Theme.metalLo }
                    GradientStop { position: 1.0; color: Theme.bgMid }
                }
                border.color: "#242A36"
                border.width: 0

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 16

                    ColumnLayout {
                        spacing: 2
                        Text {
                            text: "ARDUINO MIXER"
                            color: Theme.textPrimary
                            font: Theme.fontBrand
                            renderType: Text.QtRendering
                        }
                        Text {
                            text: "Hardware Audio Controller"
                            color: Theme.textMuted
                            font: Theme.fontSmall
                            renderType: Text.QtRendering
                        }
                    }

                    Item { Layout.fillWidth: true }

                    ColumnLayout {
                        spacing: 2
                        Text {
                            Layout.alignment: Qt.AlignRight
                            text: Mixer.connected ? ("Connected  " + Mixer.portName) : "Not connected"
                            color: Mixer.connected ? Theme.meterGreen : Theme.textMuted
                            font: Theme.fontSmall
                            renderType: Text.QtRendering
                        }
                        Text {
                            Layout.alignment: Qt.AlignRight
                            text: "v" + Mixer.version + "  |  " + Mixer.fps + " FPS  |  Audio Engine"
                            color: Theme.textDim
                            font: Theme.fontSmall
                            renderType: Text.QtRendering
                        }
                        Text {
                            Layout.alignment: Qt.AlignRight
                            text: Mixer.activeChannels + " Channels Active"
                            color: Theme.textMuted
                            font: Theme.fontSmall
                            renderType: Text.QtRendering
                        }
                    }
                }

                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: 1
                    color: "#242A36"
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: 16
                Layout.topMargin: 12
                Layout.bottomMargin: 8
                spacing: 16

                MasterModule {
                    master: Mixer.master
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 14

                    Repeater {
                        model: Mixer.channels
                        delegate: ChannelModule {
                            required property var modelData
                            required property int index
                            channel: modelData
                            channelIndex: index
                            isPickerOpen: Mixer.pickerChannel === index
                            Layout.fillHeight: true
                            Layout.fillWidth: true
                            Layout.preferredWidth: 112
                        }
                    }
                }
            }

            Text {
                Layout.alignment: Qt.AlignHCenter
                Layout.bottomMargin: 6
                text: "GPU-rendered UI  |  Qt Quick Scene Graph"
                color: "#404650"
                font: Theme.fontSmall
                renderType: Text.QtRendering
            }
        }
    }
}
