import QtQuick
import QtQuick.Layouts

Rectangle {
    id: card
    property string title
    property string note
    default property alias content: body.data

    color: Theme.card
    radius: 14
    implicitWidth: 300
    implicitHeight: column.implicitHeight + 36
    Layout.fillWidth: true

    ColumnLayout {
        id: column
        anchors.fill: parent
        anchors.margins: 18
        spacing: 12
        Text {
            visible: card.title !== ""
            text: card.title
            color: Theme.text
            font.pixelSize: 16
            font.weight: Font.DemiBold
        }
        Text {
            visible: card.note !== ""
            text: card.note
            color: Theme.dim
            font.pixelSize: 13
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
        ColumnLayout {
            id: body
            spacing: 12
            Layout.fillWidth: true
            Layout.fillHeight: true
        }
    }
}
