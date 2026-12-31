import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Streamer

ApplicationWindow {
    id: window
    property int page: 0
    width: 1080
    height: 780
    minimumWidth: 860
    minimumHeight: 600
    visible: true
    title: "STM32F4 Audio Streamer"
    color: Theme.background

    RowLayout {
        anchors.fill: parent
        spacing: 0
        ColumnLayout {
            Layout.margins: 16
            Layout.preferredWidth: 190
            Layout.maximumWidth: 190
            Layout.fillHeight: true
            spacing: 6
            Text { text: "Audio Streamer"; color: Theme.text; font.pixelSize: 20; font.weight: Font.Bold; Layout.leftMargin: 10; Layout.topMargin: 8; Layout.bottomMargin: 18 }
            Repeater {
                model: [ // icons: 24 x 24, drawn with lines
                    {name: qsTr("Home"), icon: "M3 11 L12 3.5 L21 11 M5.5 9 V20 H10 V14 H14 V20 H18.5 V9"},
                    {name: qsTr("Presets"), icon: "M12 3 L14.7 8.9 L21 9.6 L16.3 13.9 L17.6 20.2 L12 17 L6.4 20.2 L7.7 13.9 L3 9.6 L9.3 8.9 Z"},
                    {name: qsTr("Fun"), icon: "M21 12 A9 9 0 1 1 3 12 A9 9 0 1 1 21 12 Z M8 14 Q12 18.5 16 14 M9 9 V10 M15 9 V10"},
                    {name: qsTr("Sound"), icon: "M4 9.5 H7.5 L12 5.5 V18.5 L7.5 14.5 H4 Z M15 9 Q17 12 15 15 M18 6.5 Q21.5 12 18 17.5"},
                    {name: qsTr("Mic"), icon: "M12 3 A3 3 0 0 1 15 6 V11 A3 3 0 0 1 9 11 V6 A3 3 0 0 1 12 3 Z M6 11 A6 6 0 0 0 18 11 M12 17 V21"},
                    {name: qsTr("Equaliser"), icon: "M3 8 H7 M12 8 H21 M12 8 A2.5 2.5 0 1 1 7 8 A2.5 2.5 0 1 1 12 8 M3 16 H12 M17 16 H21 M17 16 A2.5 2.5 0 1 1 12 16 A2.5 2.5 0 1 1 17 16"},
                    {name: qsTr("Beam"), icon: "M12 13 V21 M13.5 11 A1.5 1.5 0 1 1 10.5 11 A1.5 1.5 0 1 1 13.5 11 M8 15 Q5 11 8 7 M16 7 Q19 11 16 15 M5 18 Q0.5 11 5 4 M19 4 Q23.5 11 19 18"},
                    {name: qsTr("Settings"), icon: "M18 12 A6 6 0 1 1 6 12 A6 6 0 1 1 18 12 M14.3 12 A2.3 2.3 0 1 1 9.7 12 A2.3 2.3 0 1 1 14.3 12 M12 3 V6 M12 18 V21 M3 12 H6 M18 12 H21 M5.6 5.6 L7.8 7.8 M16.2 16.2 L18.4 18.4 M5.6 18.4 L7.8 16.2 M16.2 7.8 L18.4 5.6"}]
                NavButton {
                    required property int index
                    required property var modelData
                    objectName: "nav" + index
                    text: modelData.name
                    drawing: modelData.icon
                    selected: window.page === index
                    onClicked: window.page = index
                }
            }
            Item { Layout.fillHeight: true }
            RowLayout {
                spacing: 8
                Layout.leftMargin: 10
                Rectangle { implicitWidth: 9; implicitHeight: 9; radius: 5; color: Board.connected ? Theme.accent : Theme.error }
                Text { text: Board.connected ? qsTr("Board connected") : qsTr("Board not found"); color: Theme.dim; font.pixelSize: 13 }
            }
        }
        Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: Theme.line }
        ColumnLayout {
            spacing: 0
            Rectangle {
                visible: !Board.connected
                Layout.fillWidth: true
                Layout.margins: 20
                Layout.bottomMargin: 0
                implicitHeight: 46
                radius: 10
                color: Theme.raised
                Text { anchors.centerIn: parent; text: Board.noAccess ? qsTr("The board is connected, but you have no permission to control it. See \"Linux\" in the README.")
                                                                  : qsTr("Connect the board with its USB-C cable. The app finds it by itself."); color: Theme.warning; font.pixelSize: 14 }
            }
            StackLayout {
                currentIndex: window.page
                Repeater {
                    model: [home, presets, fun, sound, mic, equaliser, beam, settings]
                    Flickable {
                        id: scroll
                        required property Component modelData
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        contentWidth: width
                        contentHeight: loader.height + 40
                        ScrollBar.vertical: ScrollBar {}
                        Loader {
                            id: loader
                            x: 20
                            y: 20
                            width: scroll.width - 40
                            height: Math.max(implicitHeight, scroll.height - 40)
                            sourceComponent: scroll.modelData
                        }
                    }
                }
            }
        }
    }
    Component { id: home; HomePage { onVoicesWanted: window.page = 2 } }
    Component { id: presets; PresetsPage {} }
    Component { id: fun; FunPage {} }
    Component { id: sound; SoundPage {} }
    Component { id: mic; MicPage {} }
    Component { id: equaliser; EqualiserPage {} }
    Component { id: beam; BeamPage {} }
    Component { id: settings; SettingsPage {} }
}
