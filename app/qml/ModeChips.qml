import QtQuick
import Streamer

Flow {
    spacing: 8
    Repeater {
        model: [qsTr("Mic 1"), qsTr("Mic 2"), qsTr("Beam"), qsTr("Directional")]
        Chip {
            required property int index
            required property string modelData
            objectName: "mode" + index
            text: modelData
            selected: Board.connected && Board.mode === index
            onClicked: Board.mode = index
        }
    }
}
