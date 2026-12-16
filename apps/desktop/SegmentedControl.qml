import QtQuick
import QtQuick.Controls.Basic

// Equal segments that show one selection. The owner keeps currentIndex up to date.
Item {
    id: control
    required property var colors
    required property string fontName
    required property var segments
    property int currentIndex: -1
    property bool available: true
    property bool prominent: false
    property var hints: []
    property string disabledReason: "This setting is temporarily unavailable."
    property string accessibleName: ""
    signal activated(int index)

    implicitWidth: 240
    implicitHeight: 36
    Accessible.role: Accessible.Grouping
    Accessible.name: accessibleName

    function focusSegment(index) {
        const next = options.itemAt(index)
        if (next) next.forceActiveFocus(Qt.TabFocusReason)
    }

    HoverHandler {
        id: pointer
        enabled: !control.available
        cursorShape: Qt.ForbiddenCursor
    }
    ToolTip.visible: !available && pointer.hovered
    ToolTip.text: disabledReason
    ToolTip.delay: 400
    ToolTip.timeout: 5000

    Rectangle {
        anchors.fill: parent
        radius: 8
        color: control.colors.field
        border.color: control.colors.line
    }
    Row {
        id: track
        anchors.fill: parent
        anchors.margins: 3
        Repeater {
            id: options
            model: control.segments
            AbstractButton {
                id: segment
                required property int index
                required property string modelData
                readonly property bool selected: index === control.currentIndex
                objectName: "segment" + index
                width: track.width / options.count
                height: track.height
                text: modelData
                enabled: control.available
                hoverEnabled: true
                // One Tab stop for the group. Arrow keys move inside it.
                focusPolicy: index === Math.max(0, control.currentIndex) ? Qt.StrongFocus : Qt.ClickFocus
                Accessible.role: Accessible.RadioButton
                Accessible.name: text
                Accessible.checkable: true
                Accessible.checked: selected
                onClicked: control.activated(index)
                Keys.onLeftPressed: control.focusSegment(index - 1)
                Keys.onRightPressed: control.focusSegment(index + 1)
                Keys.onReturnPressed: clicked()
                Keys.onEnterPressed: clicked()
                ToolTip.visible: hovered && ToolTip.text.length > 0
                ToolTip.text: control.hints[index] || ""
                ToolTip.delay: 400
                HoverHandler {
                    enabled: segment.enabled
                    cursorShape: Qt.PointingHandCursor
                }
                contentItem: Text {
                    text: segment.text
                    font.family: control.fontName
                    font.pixelSize: 13
                    font.weight: segment.selected ? Font.DemiBold : Font.Medium
                    color: !segment.enabled ? control.colors.muted
                         : segment.selected && control.prominent ? control.colors.primaryInk : control.colors.ink
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                }
                background: Rectangle {
                    radius: 6
                    color: segment.selected ? (control.prominent && segment.enabled ? control.colors.accent : control.colors.selected)
                         : segment.down ? control.colors.pressed
                         : segment.hovered ? control.colors.hover : "transparent"
                    border.width: segment.visualFocus ? 2 : 1
                    border.color: segment.visualFocus ? (segment.selected && control.prominent ? control.colors.ink : control.colors.accent)
                                : segment.selected ? (control.prominent && segment.enabled ? control.colors.accent : control.colors.strongLine)
                                : "transparent"
                }
            }
        }
    }
}
