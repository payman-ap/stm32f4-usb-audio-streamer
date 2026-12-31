import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

AbstractButton {
    id: button
    property bool playing: false
    property real progress: 0 // 0 to 1
    Layout.fillWidth: true
    implicitHeight: 64
    opacity: enabled ? 1 : 0.4
    Accessible.name: text
    background: Rectangle {
        radius: 12
        color: button.hovered ? Qt.lighter(Theme.raised, 1.25) : Theme.raised
        border.width: button.playing || button.visualFocus ? 2 : 0
        border.color: button.playing ? Theme.accent : Theme.text
        Rectangle {
            visible: button.playing
            x: 12
            y: parent.height - 12
            width: (parent.width - 24) * button.progress
            height: 4
            radius: 2
            color: Theme.accent
        }
    }
    contentItem: Text {
        text: button.text
        color: Theme.text
        font.pixelSize: 15
        font.weight: Font.DemiBold
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
}
