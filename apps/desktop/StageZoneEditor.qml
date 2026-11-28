import QtQuick

Item {
    id: editor
    required property rect viewport
    required property rect zone
    required property color stroke
    signal zoneSelected(rect area)
    property point first
    property point last
    readonly property rect selection: pad.pressed
        ? Qt.rect(Math.min(first.x,last.x),Math.min(first.y,last.y),
                  Math.abs(first.x-last.x),Math.abs(first.y-last.y))
        : zone

    function sourcePoint(x, y) {
        const col = (x / width - viewport.x) / viewport.width
        const row = (y / height - viewport.y) / viewport.height
        return Qt.point(Math.max(0,Math.min(1,col)),Math.max(0,Math.min(1,row)))
    }

    Rectangle {
        x: (editor.viewport.x + editor.selection.x * editor.viewport.width) * editor.width
        y: (editor.viewport.y + editor.selection.y * editor.viewport.height) * editor.height
        width: editor.selection.width * editor.viewport.width * editor.width
        height: editor.selection.height * editor.viewport.height * editor.height
        color: Qt.alpha(editor.stroke,0.16)
        border.color: editor.stroke
        border.width: 2
    }
    MouseArea {
        id: pad
        anchors.fill: parent
        preventStealing: true
        cursorShape: Qt.CrossCursor
        onPressed: mouse => {
            editor.first = editor.sourcePoint(mouse.x,mouse.y)
            editor.last = editor.first
        }
        onPositionChanged: mouse => {
            if (pressed) editor.last = editor.sourcePoint(mouse.x,mouse.y)
        }
        onReleased: mouse => {
            const end = editor.sourcePoint(mouse.x,mouse.y)
            const area = Qt.rect(Math.min(editor.first.x,end.x),Math.min(editor.first.y,end.y),
                                 Math.abs(editor.first.x-end.x),Math.abs(editor.first.y-end.y))
            if (area.width >= 0.05 && area.height >= 0.05) editor.zoneSelected(area)
        }
    }
}
