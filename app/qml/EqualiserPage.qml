import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Shapes
import Streamer

ColumnLayout {
    id: page
    spacing: 16
    readonly property bool active: Board.connected && Board.eqOn === 1

    Card {
        title: qsTr("Equaliser")
        note: qsTr("Shapes the sound of your microphone, after the voice effect. Left is low sound, right is high sound. Sounds from the Fun page and from the computer are not changed.")
        enabled: Board.connected
        Layout.fillHeight: true
        Toggle {
            objectName: "eqToggle"
            text: qsTr("On")
            checked: Board.eqOn === 1
            onToggled: { Board.eqOn = checked ? 1 : 0; checked = Qt.binding(() => Board.eqOn === 1) }
        }
        Item {
            id: plot
            readonly property real range: 18 // dB from the middle to the top
            Layout.fillWidth: true
            Layout.preferredHeight: 150
            Repeater {
                model: [12, 6, 0, -6, -12]
                Item {
                    required property int modelData
                    y: plot.height * (1 - modelData / plot.range) / 2
                    width: plot.width
                    Rectangle { width: parent.width; height: 1; color: parent.modelData === 0 ? Theme.dim : Theme.line; opacity: parent.modelData === 0 ? 0.6 : 1 }
                    Text { text: (parent.modelData > 0 ? "+" : "") + parent.modelData; color: Theme.dim; font.pixelSize: 11; anchors.right: parent.right; y: 2 }
                }
            }
            Shape {
                anchors.fill: parent
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    strokeColor: page.active ? Theme.accent : Theme.dim
                    strokeWidth: 2.5
                    fillColor: "transparent"
                    PathPolyline { path: EqCurve.points(Board.eq, plot.width, plot.height, plot.range) }
                }
            }
        }
        RowLayout {
            spacing: 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            Repeater {
                model: EqCurve.bands
                ColumnLayout {
                    id: band
                    required property int index
                    required property string modelData
                    readonly property int gain: Board.eq[index] ?? 0
                    spacing: 4
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.maximumWidth: 1000 // otherwise only as wide as the slider
                    Text {
                        text: (band.gain > 0 ? "+" : "") + band.gain
                        color: band.gain === 0 || !page.active ? Theme.dim : Theme.accent
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                        Layout.alignment: Qt.AlignHCenter
                    }
                    Slider {
                        id: slider
                        objectName: "eq" + band.index
                        orientation: Qt.Vertical
                        from: -EqCurve.maxDb; to: EqCurve.maxDb
                        stepSize: 1
                        snapMode: Slider.SnapAlways
                        topPadding: 0
                        bottomPadding: 0
                        Layout.alignment: Qt.AlignHCenter
                        Layout.fillHeight: true
                        Layout.minimumHeight: 150
                        implicitWidth: 40
                        Accessible.name: qsTr("%1 hertz").arg(band.modelData)
                        onMoved: Board.setEqBand(band.index, value)
                        // Follows the board, except while it is being dragged
                        Binding { target: slider; property: "value"; value: band.gain; when: !slider.pressed; restoreMode: Binding.RestoreNone }
                        background: Rectangle {
                            x: (slider.width - width) / 2
                            width: 6
                            height: slider.height
                            radius: 3
                            color: Theme.raised
                            Rectangle { // from 0 dB to the handle
                                readonly property real middle: parent.height / 2
                                readonly property real at: slider.handle.y + slider.handle.height / 2
                                y: Math.min(middle, at)
                                width: parent.width
                                height: Math.abs(middle - at)
                                radius: 3
                                color: page.active ? Theme.accent : Theme.dim
                            }
                        }
                        handle: Rectangle {
                            x: (slider.width - width) / 2
                            y: slider.visualPosition * (slider.height - height)
                            width: 20
                            height: 20
                            radius: 10
                            color: slider.enabled ? Theme.text : Theme.dim
                            border.width: slider.visualFocus ? 3 : 0
                            border.color: Theme.accent
                        }
                    }
                    Text { text: band.modelData; color: Theme.dim; font.pixelSize: 13; Layout.alignment: Qt.AlignHCenter }
                }
            }
        }
        RowLayout {
            spacing: 12
            Chip {
                objectName: "eqFlat"
                text: qsTr("All to 0")
                enabled: Board.eq.some(g => g !== 0)
                onClicked: { for (let i = 0; i < Board.eq.length; ++i) Board.setEqBand(i, 0) }
            }
            Text {
                text: qsTr("Frequencies in hertz, changes in dB. Sound below 80 Hz is always removed.")
                color: Theme.dim
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
        }
    }
}
