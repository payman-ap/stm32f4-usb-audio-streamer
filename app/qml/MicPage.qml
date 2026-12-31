import QtQuick
import QtQuick.Layouts
import Streamer

ColumnLayout {
    id: page
    spacing: 16
    property string matchResult

    Connections {
        target: Board
        function onMatchFinished(correctionDb) {
            page.matchResult = qsTr("Done: mic 2 is corrected by %1 dB.").arg(correctionDb.toFixed(1))
        }
    }

    Card {
        title: qsTr("Level")
        note: qsTr("All programs on the computer get this level. The board limits loud sounds, so they do not distort.")
        enabled: Board.connected
        LabeledSlider {
            objectName: "gainSlider"
            label: qsTr("Gain")
            from: 0; to: 40
            value: Board.gain
            valueText: "+" + Board.gain + " dB"
            onMoved: v => Board.gain = v
        }
        LevelMeter { label: qsTr("Output"); db: Board.outDb }
        Text {
            text: Board.limiterDb < -0.5 ? qsTr("Limiter active: %1 dB. Lower the gain if this stays on.").arg(Board.limiterDb.toFixed(0))
                                         : qsTr("Limiter not active")
            color: Board.limiterDb < -0.5 ? Theme.warning : Theme.dim
            font.pixelSize: 13
        }
    }

    Card {
        title: qsTr("Sound output of the board")
        note: qsTr("The jack on the PCM5102 is a line output, made for powered speakers. Headphones may be quiet or thin.")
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

    Card {
        title: qsTr("Match the microphones")
        note: qsTr("Beam and Directional need both microphones equally loud. Play steady noise, such as a fan, from a few meters away, then press the button and stay quiet for 3 seconds.")
        enabled: Board.connected
        RowLayout {
            spacing: 12
            Chip {
                objectName: "matchButton"
                text: Board.matchProgress >= 0 ? qsTr("Measuring… %1 %").arg(Math.round(Board.matchProgress * 100)) : qsTr("Match now")
                selected: Board.matchProgress >= 0
                onClicked: { page.matchResult = ""; Board.matchMicrophones() }
            }
            Text { text: page.matchResult; color: Theme.dim; font.pixelSize: 13; Layout.fillWidth: true }
        }
        LabeledSlider {
            objectName: "trimSlider"
            label: qsTr("Correction for mic 2")
            from: -60; to: 60
            value: Board.trim
            valueText: (Board.trim / 10).toFixed(1) + " dB"
            onMoved: v => Board.trim = v
        }
    }
    Item { Layout.fillHeight: true }
}
