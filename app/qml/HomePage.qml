import QtQuick
import QtQuick.Layouts
import Streamer

ColumnLayout {
    spacing: 16

    Card {
        id: scope
        property bool waveform: false
        title: qsTr("Live sound")
        Layout.fillHeight: true
        Layout.minimumHeight: 260
        RowLayout {
            spacing: 8
            Chip { objectName: "spectrumChip"; text: qsTr("Spectrum"); selected: !scope.waveform; onClicked: scope.waveform = false }
            Chip { objectName: "waveformChip"; text: qsTr("Waveform"); selected: scope.waveform; onClicked: scope.waveform = true }
            Item { Layout.fillWidth: true }
            Text {
                visible: AudioEngine.running && !AudioEngine.raw
                text: qsTr("Windows sound enhancements are active")
                color: Theme.warning
                font.pixelSize: 12
            }
        }
        SignalView {
            engine: AudioEngine
            waveform: scope.waveform
            color: Theme.accent
            gridColor: Theme.line
            textColor: Theme.dim
            Layout.fillWidth: true
            Layout.fillHeight: true
        }
    }

    RowLayout {
        spacing: 16
        Layout.fillHeight: false
        Card {
            title: qsTr("Microphone")
            Layout.fillHeight: true
            Layout.preferredWidth: 1
            enabled: Board.connected
            ModeChips { Layout.fillWidth: true }
            LevelMeter { label: qsTr("Mic 1"); db: Board.mic1Db }
            LevelMeter { label: qsTr("Mic 2"); db: Board.mic2Db }
            LevelMeter { label: qsTr("Output"); db: Board.outDb }
            RowLayout {
                spacing: 8
                Text { text: qsTr("Voice"); color: Theme.dim; font.pixelSize: 13; Layout.rightMargin: 8 }
                Repeater {
                    model: [qsTr("Normal"), qsTr("Anonymous")]
                    Chip {
                        required property int index
                        required property string modelData
                        objectName: "voice" + index
                        text: modelData
                        selected: Board.connected && Board.voice === index
                        onClicked: Board.voice = index
                    }
                }
            }
            Toggle {
                id: noiseToggle
                property int strength: 15 // the last one used, to switch back to
                objectName: "noiseToggle"
                text: Board.noise > 0 ? qsTr("Noise reduction (%1 dB)").arg(Board.noise) : qsTr("Noise reduction")
                checked: Board.noise > 0
                onToggled: { Board.noise = checked ? strength : 0; checked = Qt.binding(() => Board.noise > 0) }
                Connections {
                    target: Board
                    function onSettingsChanged() { if (Board.noise > 0) noiseToggle.strength = Board.noise }
                }
            }
            Toggle {
                objectName: "muteToggle"
                text: qsTr("Mute")
                checked: Board.mute === 1
                onToggled: { Board.mute = checked ? 1 : 0; checked = Qt.binding(() => Board.mute === 1) }
            }
            Item { Layout.fillHeight: true }
        }
        Card {
            title: qsTr("Hear yourself")
            note: qsTr("Records 5 seconds, then plays them on this computer. Good for comparing the modes.")
            Layout.fillHeight: true
            Layout.preferredWidth: 1
            RowLayout {
                spacing: 8
                Chip {
                    objectName: "takeButton"
                    enabled: AudioEngine.running || AudioEngine.takeState !== AudioEngine.Idle
                    text: AudioEngine.takeState === AudioEngine.Idle ? qsTr("Record and play")
                        : AudioEngine.takeState === AudioEngine.Recording ? qsTr("Recording… stop") : qsTr("Playing… stop")
                    selected: AudioEngine.takeState !== AudioEngine.Idle
                    onClicked: AudioEngine.takeState === AudioEngine.Idle ? AudioEngine.recordTake() : AudioEngine.stopTake()
                }
                Chip {
                    text: qsTr("Play again")
                    visible: AudioEngine.hasTake && AudioEngine.takeState === AudioEngine.Idle
                    onClicked: AudioEngine.playTake()
                }
            }
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 6
                radius: 3
                color: Theme.raised
                Rectangle {
                    width: parent.width * AudioEngine.takeProgress
                    height: 6
                    radius: 3
                    color: AudioEngine.takeState === AudioEngine.Recording ? Theme.error : Theme.accent
                }
            }
            Toggle {
                objectName: "listenToggle"
                text: qsTr("Listen live (use headphones)")
                checked: AudioEngine.listening
                onToggled: { AudioEngine.listening = checked; checked = Qt.binding(() => AudioEngine.listening) }
            }
            LabeledSlider {
                label: qsTr("Volume on this computer")
                from: 0; to: 100
                value: AudioEngine.volume * 100
                valueText: Math.round(AudioEngine.volume * 100) + " %"
                onMoved: v => AudioEngine.volume = v / 100
            }
            Item { Layout.fillHeight: true }
        }
    }
}
