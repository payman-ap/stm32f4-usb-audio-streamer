import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Shapes

AbstractButton {
    id: button
    property string drawing // SVG path, 24 x 24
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
        spacing: 11
        Shape {
            Layout.preferredWidth: 24
            Layout.preferredHeight: 24
            scale: 0.85
            preferredRendererType: Shape.CurveRenderer
            Layout.leftMargin: 7
            ShapePath {
                strokeColor: button.selected ? Theme.accent : Theme.dim
                strokeWidth: 1.7
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                joinStyle: ShapePath.RoundJoin
                PathSvg { path: button.drawing }
            }
        }
        Text {
            text: button.text
            font.pixelSize: 15
            color: button.selected ? Theme.text : Theme.dim
            Layout.fillWidth: true
        }
    }
}
