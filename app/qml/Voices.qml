pragma Singleton
import QtQuick

// The voice effects. The index is the number on the board, see firmware/src/voice_fx.h.
QtObject {
    readonly property var names: [qsTr("Normal"), qsTr("Anonymous"), qsTr("Deep"), qsTr("High"), qsTr("Robot"), qsTr("Radio"), qsTr("Cave")]
    readonly property var order: [0, 2, 3, 4, 5, 6, 1]
    readonly property var notes: [
        qsTr("Your own voice."),
        qsTr("Three lower voices at once, rough and metallic. A disguise for fun: it does not protect your identity."),
        qsTr("Your voice, 25 % lower."),
        qsTr("Your voice, 40 % higher."),
        qsTr("Always the same pitch, whatever you do with your voice."),
        qsTr("Like an old radio or walkie-talkie."),
        qsTr("With echoes that slowly fade away.")]
}
