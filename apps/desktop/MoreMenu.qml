import QtQuick
import QtQuick.Controls.Basic

// Occasional commands and app details. It reports choices to its owner.
Menu {
    id: options
    required property var colors
    required property string fontName
    property string theme: "slate"
    property bool patternRunning: false
    property bool patternAvailable: true
    property string details: ""
    signal patternToggled()
    signal themeSelected(string theme)
    signal updatesRequested()
    signal donateRequested()
    signal creditRequested()

    width: 264
    padding: 4
    delegate: Entry {}
    background: Surface {}

    component Surface: Rectangle {
        implicitWidth: 180
        color: options.colors.menu
        radius: 8
        border.color: options.colors.line
    }
    component Entry: MenuItem {
        id: entry
        implicitHeight: 34
        leftPadding: 12
        rightPadding: 12
        font.family: options.fontName
        font.pixelSize: 13
        HoverHandler {
            enabled: entry.enabled
            cursorShape: Qt.PointingHandCursor
        }
        indicator: null
        arrow: null
        contentItem: Item {
            Text {
                anchors.fill: parent
                anchors.rightMargin: 20
                text: entry.text
                font: entry.font
                color: entry.enabled ? options.colors.ink : options.colors.muted
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
            Canvas {
                id: mark
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                width: 12
                height: 12
                visible: !!entry.subMenu || entry.checked
                readonly property color stroke: options.colors.ink
                onStrokeChanged: requestPaint()
                onPaint: {
                    const ctx = getContext("2d")
                    ctx.clearRect(0, 0, width, height)
                    ctx.strokeStyle = stroke
                    ctx.lineWidth = 1.5
                    ctx.beginPath()
                    if (entry.subMenu) {
                        ctx.moveTo(4, 2)
                        ctx.lineTo(8, 6)
                        ctx.lineTo(4, 10)
                    } else {
                        ctx.moveTo(1, 6)
                        ctx.lineTo(4.5, 9.5)
                        ctx.lineTo(11, 2.5)
                    }
                    ctx.stroke()
                }
            }
        }
        background: Rectangle {
            radius: 6
            color: entry.highlighted && entry.enabled ? options.colors.selected : "transparent"
        }
    }
    component ThemeEntry: Entry {
        required property string themeId
        checked: options.theme === themeId
        onTriggered: options.themeSelected(themeId)
    }
    component Divider: MenuSeparator {
        topPadding: 4
        bottomPadding: 4
        contentItem: Rectangle { implicitHeight: 1; color: options.colors.line }
    }

    Entry {
        objectName: "patternEntry"
        text: options.patternRunning ? "Stop test pattern" : "Start test pattern"
        enabled: options.patternAvailable
        onTriggered: options.patternToggled()
    }
    Menu {
        title: "Theme"
        width: 180
        padding: 4
        background: Surface {}
        ThemeEntry { text: "Slate Dark"; themeId: "slate" }
        ThemeEntry { text: "Midnight"; themeId: "midnight" }
        ThemeEntry { text: "Light"; themeId: "light" }
        ThemeEntry { text: "Warm Light"; themeId: "warm" }
    }
    Divider {}
    Entry { text: "Check for updates…"; onTriggered: options.updatesRequested() }
    Entry { text: "Donate…"; onTriggered: options.donateRequested() }
    Entry { text: "Developed by Rommel Cuneta"; onTriggered: options.creditRequested() }
    Divider {}
    MenuItem {
        id: about
        enabled: false
        leftPadding: 12
        rightPadding: 12
        topPadding: 4
        bottomPadding: 8
        contentItem: Text {
            text: options.details
            color: options.colors.muted
            font.family: options.fontName
            font.pixelSize: 12
            wrapMode: Text.WordWrap
        }
        background: null
    }
}
