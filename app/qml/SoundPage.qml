import QtQuick
import QtQuick.Layouts
import Streamer

ColumnLayout {
    spacing: 16

    Card {
        title: qsTr("Computer sound")
        note: qsTr("Sound from this computer, played by the board. The jack on the PCM5102 is a line output, made for powered speakers: headphones can sound thin.")
        enabled: Speaker.available
        LabeledSlider {
            objectName: "volumeSlider"
            label: qsTr("Volume (same as in the system)")
            from: 0; to: 100
            value: Speaker.volume * 100
            valueText: Speaker.muted ? qsTr("Muted") : Math.round(Speaker.volume * 100) + " %"
            onMoved: v => Speaker.volume = v / 100
        }
        Toggle {
            objectName: "speakerMute"
            text: qsTr("Mute")
            checked: Speaker.muted
            onToggled: { Speaker.muted = checked; checked = Qt.binding(() => Speaker.muted) }
        }
        LevelMeter { label: qsTr("Left"); db: Board.playing ? Board.playLeftDb : -130 }
        LevelMeter { label: qsTr("Right"); db: Board.playing ? Board.playRightDb : -130 }
        RowLayout {
            visible: Speaker.available
            spacing: 12
            Text {
                text: Speaker.isDefault ? qsTr("This computer plays its sound on the board.")
                                        : qsTr("This computer plays its sound on another device.")
                color: Theme.dim
                font.pixelSize: 13
                Layout.fillWidth: true
            }
            Chip { visible: Qt.platform.os === "windows"; text: qsTr("Choose in Windows"); onClicked: Qt.openUrlExternally("ms-settings:sound") }
        }
    }

    Card {
        title: qsTr("Extras in the output")
        enabled: Board.connected
        LabeledSlider {
            objectName: "monitorSlider"
            label: qsTr("Microphone in the output")
            from: 0; to: 100
            value: Board.monitor
            valueText: Board.monitor === 0 ? qsTr("Off") : Board.monitor + " %"
            onMoved: v => Board.monitor = v
        }
        Text {
            visible: Board.monitor > 0
            text: qsTr("Speakers near the microphones can howl. Start low.")
            color: Theme.warning
            font.pixelSize: 13
        }
        Chip {
            objectName: "toneButton"
            text: Board.test === Board.TestTone ? qsTr("Stop test sound") : qsTr("Play test sound")
            selected: Board.test === Board.TestTone
            onClicked: Board.test = Board.test === Board.TestTone ? Board.TestOff : Board.TestTone
        }
        Text {
            text: qsTr("One low beep on the left, then two high beeps on the right.")
            color: Theme.dim
            font.pixelSize: 13
        }
    }
    Item { Layout.fillHeight: true }
}
