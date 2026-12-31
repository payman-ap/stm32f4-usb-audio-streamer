import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Streamer

ColumnLayout {
    id: page
    spacing: 16
    readonly property int ready: Board.presets.filter(p => p.ready).length
    readonly property int free: Board.presets.findIndex(p => p.name === "")
    readonly property int own: Board.presets.filter(p => !p.ready && p.name !== "").length

    Card {
        title: qsTr("Ready-made")
        note: qsTr("These set voice, noise reduction, equaliser and the loudness of the sounds. Your microphone mode and gain stay as they are.")
        enabled: Board.connected
        GridLayout {
            columns: 2
            columnSpacing: 12
            rowSpacing: 12
            Repeater {
                model: page.ready
                PresetButton {
                    required property int index
                    number: index
                    objectName: "preset" + index
                    note: [qsTr("Your own voice with light noise reduction."), qsTr("Less boom and clearer speech, stronger noise reduction, quieter sounds."),
                           qsTr("Deep voice with more bass, louder sounds."), qsTr("Disguised voice, strong noise reduction. For fun: it does not protect your identity.")][index] ?? ""
                }
            }
        }
    }

    Card {
        title: qsTr("Your own")
        note: qsTr("Set everything the way you like, then save it here under a name. Your presets are kept on the board, so they are also there on another computer. Also saved: microphone mode, angle and gain. Not saved: mute and the matching of the microphones.")
        enabled: Board.connected
        RowLayout {
            spacing: 8
            TextField {
                id: field
                objectName: "presetName"
                readonly property string name: text.trim()
                readonly property int same: Board.presets.findIndex(p => p.name === name)
                readonly property bool taken: name !== "" && same >= 0 && Board.presets[same].ready
                readonly property int place: name === "" || taken ? -1 : same >= 0 ? same : page.free
                placeholderText: qsTr("Name, for example Work")
                Accessible.name: qsTr("Name of the new preset")
                maximumLength: 27
                color: Theme.text
                placeholderTextColor: Theme.dim
                selectionColor: Theme.accent
                selectedTextColor: Theme.accentText
                font.pixelSize: 14
                leftPadding: 14
                implicitHeight: 38
                Layout.preferredWidth: 260
                background: Rectangle { radius: 10; color: Theme.background; border.color: field.activeFocus ? Theme.accent : Theme.line; border.width: field.activeFocus ? 2 : 1 }
                onAccepted: save()
                function save() {
                    if (place < 0) return
                    Board.savePreset(place, name)
                    clear()
                }
            }
            Chip {
                objectName: "presetSave"
                text: field.place >= 0 && field.same >= 0 ? qsTr("Replace") : qsTr("Save current settings")
                enabled: field.place >= 0
                onClicked: field.save()
            }
            Text {
                text: field.taken ? qsTr("This name is ready-made. Please choose another.")
                    : page.free < 0 && page.own > 0 ? qsTr("All %1 places are used. Delete or replace one.").arg(page.own) : ""
                color: Theme.warning
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
        }
        GridLayout {
            visible: page.own > 0
            columns: 2
            columnSpacing: 12
            rowSpacing: 12
            Repeater {
                model: Math.max(0, Board.presets.length - page.ready)
                PresetButton {
                    required property int index
                    number: page.ready + index
                    objectName: "preset" + number
                }
            }
            Item { visible: page.own % 2 === 1; Layout.fillWidth: true; Layout.preferredWidth: 1 }
        }
        Text { visible: Board.connected && page.own === 0; text: qsTr("Nothing saved yet."); color: Theme.dim; font.pixelSize: 13 }
    }
    Item { Layout.fillHeight: true }
}
