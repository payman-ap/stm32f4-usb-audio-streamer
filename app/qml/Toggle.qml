import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Switch {
    id: root
    Layout.fillWidth: true
    implicitHeight: 34
    leftPadding: 0
    opacity: enabled ? 1 : 0.4
    indicator: Rectangle {
        x: root.width - width
        y: (root.height - height) / 2
        width: 46
        height: 26
        radius: 13
        color: root.checked ? Theme.accent : Theme.raised
        border.width: root.visualFocus ? 2 : 0
        border.color: Theme.text
        Rectangle {
            x: root.checked ? 23 : 3
            y: 3
            width: 20
            height: 20
            radius: 10
            color: root.checked ? Theme.accentText : Theme.text
            Behavior on x { NumberAnimation { duration: 100 } }
        }
    }
    contentItem: Text {
        text: root.text
        color: Theme.text
        font.pixelSize: 14
        verticalAlignment: Text.AlignVCenter
        rightPadding: 56
    }
}
