import QtQuick
import QtQuick.Layouts

// Lists each shot action with the keys that trigger it.
ColumnLayout {
    id: list
    required property var colors
    required property string fontName
    // Each entry has a name and the key pressed with the modifiers.
    required property var shortcuts
    property bool global: false
    readonly property var modifiers: global ? ["Ctrl", "Alt"] : ["Ctrl"]

    spacing: 6

    Repeater {
        model: list.shortcuts
        RowLayout {
            id: entry
            required property int index
            required property var modelData
            readonly property var keys: list.modifiers.concat([modelData.key])
            readonly property string description: modelData.name + ": " + keys.join("+")
            objectName: "shortcut" + index
            Layout.fillWidth: true
            spacing: 4
            Accessible.role: Accessible.StaticText
            Accessible.name: description
            Text {
                Layout.fillWidth: true
                text: entry.modelData.name
                color: list.colors.ink
                font.family: list.fontName
                font.pixelSize: 13
                elide: Text.ElideRight
            }
            Repeater {
                model: entry.keys
                Rectangle {
                    id: cap
                    required property string modelData
                    implicitWidth: Math.max(24, keyName.implicitWidth + 14)
                    implicitHeight: 24
                    radius: 5
                    color: list.colors.selected
                    Text {
                        id: keyName
                        anchors.centerIn: parent
                        text: cap.modelData
                        color: list.colors.ink
                        font.family: list.fontName
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }
                }
            }
        }
    }
}
