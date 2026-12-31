import QtQuick
import QtQuick.Layouts

RowLayout {
    id: root
    property string label
    property real db: -130
    readonly property real floorDb: -90
    readonly property real fraction: Math.max(0, Math.min(1, 1 - db / floorDb))
    spacing: 12
    Layout.fillWidth: true
    Text { text: root.label; color: Theme.dim; font.pixelSize: 13; Layout.preferredWidth: 52 }
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 10
        radius: 5
        color: Theme.raised
        Rectangle {
            width: parent.width * root.fraction
            height: parent.height
            radius: 5
            color: root.db > -3 ? Theme.error : root.db > -12 ? Theme.warning : Theme.accent
            Behavior on width { NumberAnimation { duration: 70 } }
        }
    }
    Text {
        text: root.db < -120 ? "–" : root.db.toFixed(0) + " dB"
        color: Theme.text
        font.pixelSize: 13
        horizontalAlignment: Text.AlignRight
        Layout.preferredWidth: 50
    }
}
