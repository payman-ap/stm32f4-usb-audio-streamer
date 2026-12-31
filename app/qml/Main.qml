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
                model: [{name: qsTr("Home"), glyph: "\uE80F"}, {name: qsTr("Presets"), glyph: "\uE734"},
                        {name: qsTr("Fun"), glyph: "\uE76E"},
                        {name: qsTr("Sound"), glyph: "\uE767"},
                        {name: qsTr("Mic"), glyph: "\uE720"},
                        {name: qsTr("Equaliser"), glyph: "\uE9E9"},
                        {name: qsTr("Beam"), glyph: "\uE704"}, {name: qsTr("Settings"), glyph: "\uE713"}]
                NavButton {
                    required property int index
                    required property var modelData
                    objectName: "nav" + index
                    text: modelData.name
                    glyph: modelData.glyph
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
                Text { anchors.centerIn: parent; text: qsTr("Connect the board with its USB-C cable. The app finds it by itself."); color: Theme.warning; font.pixelSize: 14 }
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
