import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Streamer

ColumnLayout {
    spacing: 16
    component Row2: RowLayout {
        property string name
        property string value
        property color valueColor: Theme.text
        Layout.fillWidth: true
        Text { text: parent.name; color: Theme.dim; font.pixelSize: 14; Layout.fillWidth: true }
        Text { text: parent.value; color: parent.valueColor; font.pixelSize: 14 }
    }

    Card {
        title: qsTr("Board")
        Row2 { name: qsTr("Connection"); value: Board.connected ? qsTr("Connected") : qsTr("Not found") }
        Row2 { name: qsTr("Processor load"); value: Board.connected ? Board.cpuLoad.toFixed(0) + " %" : "–" }
        Row2 { name: qsTr("Of that, sound processing"); value: Board.connected ? Board.dspLoad.toFixed(0) + " %" : "–" }
        Row2 {
            name: qsTr("Sound interruptions since power-on")
            value: Board.connected ? Board.problems : "–"
            valueColor: Board.problems > 0 ? Theme.warning : Theme.text
        }
    }
    Card {
        title: qsTr("Playback on this computer")
        note: qsTr("Used for \"Hear yourself\" on the Home page.")
        ComboBox {
            id: outputs
            objectName: "outputBox"
            Layout.fillWidth: true
            implicitHeight: 40
            palette.dark: Theme.text // the arrow
            model: AudioEngine.outputs
            currentIndex: AudioEngine.outputIndex
            onActivated: index => AudioEngine.outputIndex = index
            Accessible.name: qsTr("Sound output")
            background: Rectangle { radius: 10; color: Theme.raised; border.width: outputs.visualFocus ? 2 : 0; border.color: Theme.accent }
            contentItem: Text { text: outputs.displayText; color: Theme.text; font.pixelSize: 14; leftPadding: 14; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight }
            delegate: ItemDelegate {
                id: item
                required property string modelData
                required property int index
                width: outputs.width
                highlighted: outputs.highlightedIndex === index
                background: Rectangle { color: item.highlighted ? Theme.line : Theme.raised }
                contentItem: Text { text: item.modelData; color: Theme.text; font.pixelSize: 14; elide: Text.ElideRight }
            }
            popup.background: Rectangle { color: Theme.raised; radius: 8 }
        }
    }
    Card {
        title: qsTr("Saved on the board")
        note: qsTr("Mode, direction, gain and correction stay saved on the board, even on another computer. Mute, the test sound and the microphone in the board's output start off after power-on.")
    }
    Item { Layout.fillHeight: true }
}
