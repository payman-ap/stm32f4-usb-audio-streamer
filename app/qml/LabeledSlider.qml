import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: root
    property string label
    property string valueText
    property real value
    property alias from: slider.from
    property alias to: slider.to
    property alias stepSize: slider.stepSize
    property alias slider: slider
    signal moved(real value)

    spacing: 2
    Layout.fillWidth: true
    RowLayout {
        Text { text: root.label; color: Theme.text; font.pixelSize: 14; Layout.fillWidth: true }
        Text { text: root.valueText; color: Theme.accent; font.pixelSize: 14; font.weight: Font.DemiBold }
    }
    Slider {
        id: slider
        Layout.fillWidth: true
        implicitHeight: 30
        leftPadding: 0
        rightPadding: 0
        stepSize: 1
        snapMode: Slider.SnapAlways
        Accessible.name: root.label
        onMoved: root.moved(value)
        // Follows the outside value, except while it is being dragged
        Binding { target: slider; property: "value"; value: root.value; when: !slider.pressed; restoreMode: Binding.RestoreNone }
        background: Rectangle {
            x: slider.leftPadding
            y: slider.topPadding + slider.availableHeight / 2 - height / 2
            width: slider.availableWidth
            height: 6
            radius: 3
            color: Theme.raised
            Rectangle {
                width: slider.visualPosition * parent.width
                height: parent.height
                radius: 3
                color: slider.enabled ? Theme.accent : Theme.dim
            }
        }
        handle: Rectangle {
            x: slider.leftPadding + slider.visualPosition * (slider.availableWidth - width)
            y: slider.topPadding + slider.availableHeight / 2 - height / 2
            width: 20
            height: 20
            radius: 10
            color: slider.enabled ? Theme.text : Theme.dim
            border.width: slider.visualFocus ? 3 : 0
            border.color: Theme.accent
        }
    }
}
