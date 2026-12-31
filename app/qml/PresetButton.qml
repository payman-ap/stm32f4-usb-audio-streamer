import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Streamer

// One preset: click to use it. An own one can also be updated and deleted.
AbstractButton {
    id: button
    property int number // on the board
    property string note
    readonly property var preset: Board.presets[number] ?? {name: "", values: ({}), ready: true}
    readonly property bool active: Board.matchingPresets.includes(number)
    property string asking: "" // "update" or "delete": waits for the confirmation

    text: preset.name
    visible: text !== ""
    Accessible.name: text
    implicitHeight: 92
    Layout.fillWidth: true
    Layout.preferredWidth: 1
    onClicked: { asking = ""; Board.usePreset(number) }
    onTextChanged: asking = ""

    function summary(v) {
        const parts = [Voices.names[v.voice] ?? "", v.noise > 0 ? qsTr("noise reduction %1 dB").arg(v.noise) : qsTr("no noise reduction")]
        if (v.eqOn && v.eq.some(g => g !== 0)) parts.push(qsTr("equaliser"))
        if (v.mode !== undefined) parts.push([qsTr("mic 1"), qsTr("mic 2"), qsTr("beam"), qsTr("directional")][v.mode] ?? "")
        if (v.gain !== undefined) parts.push(qsTr("gain %1 dB").arg(v.gain))
        return parts.join(" · ")
    }

    background: Rectangle {
        radius: 12
        color: button.hovered ? Qt.lighter(Theme.raised, 1.15) : Theme.raised
        border.width: button.active || button.visualFocus ? 2 : 0
        border.color: button.active ? Theme.accent : Theme.text
    }
    contentItem: RowLayout {
        spacing: 8
        ColumnLayout {
            spacing: 4
            Layout.leftMargin: 10
            Layout.fillWidth: true
            RowLayout {
                spacing: 8
                Text {
                    text: button.text
                    textFormat: Text.PlainText
                    color: Theme.text
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    Layout.maximumWidth: button.width - (button.preset.ready ? 110 : 290)
                }
                Text { visible: button.active; text: qsTr("In use"); color: Theme.accent; font.pixelSize: 12 }
            }
            Text {
                text: button.asking === "update" ? qsTr("Replace it with the current settings?")
                    : button.asking === "delete" ? qsTr("Delete this preset?")
                    : button.note || button.summary(button.preset.values)
                color: button.asking ? Theme.warning : Theme.dim
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
        }
        Chip {
            objectName: button.objectName + "Update"
            base: Theme.card
            visible: !button.preset.ready && (button.asking !== "" || !button.active)
            text: button.asking ? qsTr("Yes") : qsTr("Update")
            onClicked: {
                if (button.asking === "update") Board.savePreset(button.number, button.text)
                if (button.asking === "delete") Board.deletePreset(button.number)
                button.asking = button.asking ? "" : "update"
            }
        }
        Chip {
            objectName: button.objectName + "Delete"
            base: Theme.card
            Layout.rightMargin: 14
            visible: !button.preset.ready
            text: button.asking ? qsTr("No") : qsTr("Delete")
            onClicked: button.asking = button.asking ? "" : "delete"
        }
    }
}
