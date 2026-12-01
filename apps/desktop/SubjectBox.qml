import QtQuick
import QtQuick.Controls.Basic

AbstractButton {
    id: candidate
    required property var detection
    required property color accent
    required property color warning
    required property color outline
    property bool showNumber: false
    property var pressedDetection: null
    readonly property var shown: pressedDetection || detection
    signal subjectSelected(int frame, int index)

    visible: !!shown
    Accessible.name: shown ? "Lock person " + (shown.personIndex + 1) : ""
    x: shown && parent ? shown.x * parent.width : 0
    y: shown && parent ? shown.y * parent.height : 0
    width: shown && parent ? shown.w * parent.width : 0
    height: shown && parent ? shown.h * parent.height : 0
    hoverEnabled: true
    HoverHandler {
        enabled: parent.enabled
        cursorShape: Qt.PointingHandCursor
    }

    onPressed: pressedDetection = detection
    onCanceled: pressedDetection = null
    onClicked: {
        const person = pressedDetection || detection
        pressedDetection = null
        if (person) subjectSelected(person.personFrame, person.personIndex)
    }

    background: Rectangle {
        color: candidate.hovered || candidate.visualFocus ? Qt.alpha(candidate.accent, 0.20) : "transparent"
        border.width: (candidate.shown && candidate.shown.current) || candidate.hovered || candidate.visualFocus ? 3 : 2
        border.color: candidate.shown && candidate.shown.current ? candidate.accent : candidate.warning
        radius: 5
    }

    Text {
        visible: candidate.showNumber && candidate.width > 27 && candidate.height > 22
        text: candidate.shown ? candidate.shown.personIndex + 1 : ""
        color: candidate.warning
        x: 5
        y: 3
        font.pixelSize: 14
        font.weight: Font.DemiBold
        style: Text.Outline
        styleColor: candidate.outline
    }
}
