import QtQuick
import QtQuick.Layouts
import QtQuick.Shapes
import Streamer

ColumnLayout {
    id: page
    spacing: 16
    readonly property bool directional: Board.mode === Board.Directional
    readonly property var explanations: [
        qsTr("Only microphone 1. It hears all directions alike."),
        qsTr("Only microphone 2. It hears all directions alike."),
        qsTr("For microphones side by side, both facing you. Adds them, aimed at the chosen angle: a little less noise, and less high sound from the sides."),
        qsTr("For microphones one behind the other, in line with your mouth. Reduces sound from behind. If both face you side by side, use Beam: this mode would weaken your voice.")]

    Card {
        title: qsTr("Mode")
        note: Board.connected ? page.explanations[Board.mode] : ""
        enabled: Board.connected
        ModeChips { Layout.fillWidth: true }
        LabeledSlider {
            objectName: "angleSlider"
            visible: Board.mode === Board.Beam
            label: qsTr("Direction")
            from: 90; to: -90 // mic 1 is on the left in the plot
            stepSize: 5
            value: Board.angle
            valueText: Board.angle === 0 ? qsTr("Straight ahead")
                : qsTr("%1° to mic %2").arg(Math.abs(Board.angle)).arg(Board.angle > 0 ? 1 : 2)
            onMoved: v => Board.angle = v
        }
        RowLayout {
            visible: Board.mode === Board.Directional
            spacing: 8
            Text { text: qsTr("Closest to your mouth"); color: Theme.text; font.pixelSize: 14 }
            Repeater {
                model: 2
                Chip {
                    required property int index
                    objectName: "front" + index
                    text: qsTr("Mic %1").arg(index + 1)
                    selected: Board.front === index
                    onClicked: Board.front = index
                }
            }
        }
    }

    Card {
        title: qsTr("What the microphones hear")
        note: qsTr("Calculated for 20 mm between the microphones, without echoes. Further out is louder; each ring is 6 dB.")
        Layout.fillHeight: true
        Layout.minimumHeight: 380
        RowLayout {
            spacing: 24
            Layout.fillWidth: true
            Layout.fillHeight: true
            Item {
                id: plot
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 270
                readonly property real radius: Math.min(width - 190, height - 44) / 2
                Item {
                    id: disc
                    width: 2 * plot.radius
                    height: width
                    anchors.centerIn: parent
                    Repeater {
                        model: 4
                        Rectangle {
                            required property int index
                            anchors.centerIn: parent
                            width: disc.width * (index + 1) / 4
                            height: width
                            radius: width / 2
                            color: "transparent"
                            border.color: Theme.line
                        }
                    }
                    Repeater {
                        model: legend.entries
                        Shape {
                            id: shape
                            required property var modelData
                            anchors.fill: parent
                            preferredRendererType: Shape.CurveRenderer
                            ShapePath {
                                strokeColor: shape.modelData.color
                                strokeWidth: 2.5
                                fillColor: "transparent"
                                PathPolyline {
                                    path: BeamPattern.curve(Board.mode, Board.angle, Board.front, shape.modelData.hz, plot.radius)
                                }
                            }
                        }
                    }
                    Repeater { // the microphones
                        model: 2
                        Rectangle {
                            required property int index
                            x: disc.width / 2 - width / 2 + (index === 0 ? -13 : 13)
                            anchors.verticalCenter: parent.verticalCenter
                            width: 20
                            height: 20
                            radius: 10
                            color: Theme.text
                            Text { anchors.centerIn: parent; text: index + 1; color: Theme.background; font.pixelSize: 12; font.weight: Font.Bold }
                        }
                    }
                }
                Text { text: page.directional ? qsTr("Side") : qsTr("Ahead"); color: Theme.dim; font.pixelSize: 12; anchors.horizontalCenter: disc.horizontalCenter; anchors.bottom: disc.top; anchors.bottomMargin: 5 }
                Text { text: page.directional ? qsTr("Side") : qsTr("Behind"); color: Theme.dim; font.pixelSize: 12; anchors.horizontalCenter: disc.horizontalCenter; anchors.top: disc.bottom; anchors.topMargin: 5 }
                Text { text: page.directional && Board.front === 0 ? qsTr("Your mouth") : qsTr("Mic 1"); color: Theme.dim; font.pixelSize: 12; anchors.verticalCenter: disc.verticalCenter; anchors.right: disc.left; anchors.rightMargin: 16 }
                Text { text: page.directional && Board.front === 1 ? qsTr("Your mouth") : qsTr("Mic 2"); color: Theme.dim; font.pixelSize: 12; anchors.verticalCenter: disc.verticalCenter; anchors.left: disc.right; anchors.leftMargin: 16 }
            }
            ColumnLayout {
                id: legend
                readonly property var entries: [
                    {hz: 500, name: "500 Hz", color: "#6aa7ff"},
                    {hz: 1000, name: "1 kHz", color: "#45dbb6"},
                    {hz: 2000, name: "2 kHz", color: "#f2b84b"},
                    {hz: 5000, name: "5 kHz", color: "#f0716a"}]
                spacing: 10
                Repeater {
                    model: legend.entries
                    RowLayout {
                        required property var modelData
                        spacing: 8
                        Rectangle { implicitWidth: 18; implicitHeight: 3; radius: 2; color: modelData.color }
                        Text { text: modelData.name; color: Theme.text; font.pixelSize: 13 }
                    }
                }
            }
        }
    }
}
