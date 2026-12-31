import QtQuick
import QtQuick.Controls.Basic

AbstractButton {
    id: chip
    property bool selected: false
    implicitHeight: 38
    implicitWidth: label.implicitWidth + 32
    opacity: enabled ? 1 : 0.4
    Accessible.name: text
    background: Rectangle {
        radius: height / 2
        color: chip.selected ? Theme.accent : chip.hovered ? Qt.lighter(Theme.raised, 1.25) : Theme.raised
        border.width: chip.visualFocus ? 2 : 0
        border.color: Theme.text
    }
    contentItem: Text {
        id: label
        text: chip.text
        color: chip.selected ? Theme.accentText : Theme.text
        font.pixelSize: 14
        font.weight: chip.selected ? Font.DemiBold : Font.Normal
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
}
