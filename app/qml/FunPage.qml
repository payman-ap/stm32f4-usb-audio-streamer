import QtQuick
import QtQuick.Layouts
import Streamer

ColumnLayout {
    spacing: 16

    Card {
        id: voices
        title: qsTr("Your voice")
        enabled: Board.connected
        note: qsTr("All programs that use the microphone hear this voice. The board remembers it, also after a restart.")
        Flow {
            Layout.fillWidth: true
            spacing: 8
            Repeater {
                model: Voices.order
                Chip {
                    required property int modelData
                    objectName: "voice" + modelData
                    text: Voices.names[modelData]
                    selected: Board.connected && Board.voice === modelData
                    onClicked: Board.voice = modelData
                }
            }
        }
        Text {
            text: Voices.notes[Board.voice] ?? ""
            color: Theme.dim
            font.pixelSize: 13
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
    }

    Card {
        title: qsTr("Sounds")
        enabled: Board.connected
        note: qsTr("Everyone who hears your microphone hears these too, even while it is muted. You hear them in the headphones on the board.")
        GridLayout {
            Layout.fillWidth: true
            columns: 3
            columnSpacing: 10
            rowSpacing: 10
            uniformCellWidths: true
            Repeater {
                model: Board.sounds
                SoundButton {
                    required property int index
                    required property string modelData
                    objectName: "sound" + index
                    text: modelData
                    playing: Board.sound === index
                    progress: Board.soundProgress
                    onClicked: Board.playSound(index)
                }
            }
        }
        Text {
            visible: Board.connected && Board.sounds.length === 0
            text: qsTr("The firmware on the board has no sounds.")
            color: Theme.warning
            font.pixelSize: 13
        }
        Chip {
            objectName: "stopSound"
            text: qsTr("Stop")
            enabled: Board.sound >= 0
            onClicked: Board.playSound(-1)
        }
        LabeledSlider {
            objectName: "soundsSlider"
            label: qsTr("Loudness of the sounds")
            from: 0; to: 100
            value: Board.soundLevel
            valueText: Board.soundLevel === 0 ? qsTr("Off") : Board.soundLevel + " %"
            onMoved: v => Board.soundLevel = v
        }
    }
    Item { Layout.fillHeight: true }
}
