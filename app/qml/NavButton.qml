import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

AbstractButton {
    id: button
    property string glyph
    property bool selected: false
    Layout.fillWidth: true
    implicitHeight: 46
    Accessible.name: text
    background: Rectangle {
        radius: 10
        color: button.selected ? Theme.raised : button.hovered ? Theme.card : "transparent"
        border.width: button.visualFocus ? 2 : 0
        border.color: Theme.accent
    }
    contentItem: RowLayout {
        spacing: 14
        Text {
            text: button.glyph
            font.family: "Segoe Fluent Icons"
            font.pixelSize: 18
            color: button.selected ? Theme.accent : Theme.dim
            Layout.leftMargin: 10
        }
        Text {
            text: button.text
            font.pixelSize: 15
            color: button.selected ? Theme.text : Theme.dim
            Layout.fillWidth: true
        }
    }
}
