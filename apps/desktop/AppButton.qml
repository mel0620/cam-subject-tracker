import QtQuick
import QtQuick.Controls.Basic
import "Palettes.js" as Palettes

Item {
    id: control
    required property var colors
    required property string fontName
    property alias text: button.text
    property alias available: button.enabled
    property string tone: "neutral"
    property string hoverHint: ""
    property string disabledReason: "This action is temporarily unavailable."
    property string accessibleName: ""
    readonly property var actionColors: Palettes.action(colors, tone)
    readonly property bool disabledHovered: !available && pointer.hovered
    signal clicked()

    implicitWidth: button.implicitWidth
    implicitHeight: 36

    // The wrapper handles hover even when the button rejects clicks and focus.
    HoverHandler {
        id: pointer
        cursorShape: control.available ? undefined : Qt.ForbiddenCursor
    }
    ToolTip.visible: pointer.hovered && ToolTip.text.length > 0
    ToolTip.text: available ? hoverHint : disabledReason
    ToolTip.delay: 400
    ToolTip.timeout: 5000

    Button {
        id: button
        anchors.fill: parent
        hoverEnabled: true
        Accessible.name: control.accessibleName || text
        font.family: control.fontName
        font.pixelSize: 13
        font.weight: Font.DemiBold
        leftPadding: 13
        rightPadding: 13
        onClicked: control.clicked()
        HoverHandler {
            enabled: button.enabled
            cursorShape: Qt.PointingHandCursor
        }
        contentItem: Text {
            text: button.text
            font: button.font
            color: button.enabled ? control.actionColors.ink : control.colors.muted
            opacity: button.enabled ? 1 : 0.7
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        background: Rectangle {
            radius: 6
            color: !button.enabled ? (control.disabledHovered ? control.colors.hover : "transparent")
                 : button.down ? control.actionColors.pressed
                 : button.hovered ? control.actionColors.hover : control.actionColors.fill
            border.color: control.disabledHovered ? control.colors.strongLine : button.visualFocus ? control.colors.accent
                        : button.enabled || control.tone === "plain" ? control.actionColors.border : control.colors.line
        }
    }
}
