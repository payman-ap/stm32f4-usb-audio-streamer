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
        title: qsTr("Noise reduction")
        note: qsTr("Lowers steady noise, such as fans and hiss. Higher values are quieter, but can make the voice sound less natural. 10 to 20 dB suits most rooms. Adds 11 ms of delay.")
        enabled: Board.connected
        LabeledSlider {
            objectName: "noiseSlider"
            label: qsTr("Lower the noise by up to")
            from: 0; to: 30
            value: Board.noise
            valueText: Board.noise === 0 ? qsTr("Off") : Board.noise + " dB"
            onMoved: v => Board.noise = v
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
