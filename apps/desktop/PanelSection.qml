import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// A side panel section that opens below its header.
ColumnLayout {
    id: section
    required property var colors
    required property string fontName
    required property string title
    property string summary: ""
    property bool expanded: false
    default property alias content: body.data

    spacing: 0

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 1
        color: section.colors.line
    }
    AbstractButton {
        id: header
        objectName: "sectionHeader"
        Layout.fillWidth: true
        implicitHeight: 44
        // The focus ring reaches past the text and stays clear of the dividers.
        leftInset: -8
        rightInset: -8
        topInset: 5
        bottomInset: 5
        padding: 0
        // Hover brightens the details. A filled row would collide with the dividers.
        readonly property color detailColor: hovered || down ? section.colors.ink : section.colors.muted
        text: section.title
        hoverEnabled: true
        Accessible.role: Accessible.Button
        Accessible.name: section.title
        Accessible.description: section.expanded ? "Expanded" : "Collapsed"
        onClicked: section.expanded = !section.expanded
        Keys.onReturnPressed: clicked()
        Keys.onEnterPressed: clicked()
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        background: Rectangle {
            radius: 6
            color: "transparent"
            border.width: header.visualFocus ? 2 : 0
            border.color: section.colors.accent
        }
        contentItem: RowLayout {
            spacing: 8
            Text {
                text: section.title
                color: section.colors.ink
                font.family: section.fontName
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }
            Text {
                objectName: "sectionSummary"
                Layout.fillWidth: true
                visible: !section.expanded
                text: section.summary
                color: header.detailColor
                Behavior on color { ColorAnimation { duration: 100 } }
                font.family: section.fontName
                font.pixelSize: 13
                horizontalAlignment: Text.AlignRight
                elide: Text.ElideRight
            }
            Item { Layout.fillWidth: true; visible: section.expanded }
            Item {
                implicitWidth: 12
                implicitHeight: 12
                rotation: section.expanded ? 90 : 0
                Behavior on rotation { NumberAnimation { duration: 120 } }
                Canvas {
                    id: chevron
                    anchors.fill: parent
                    readonly property color stroke: header.detailColor
                    onStrokeChanged: requestPaint()
                    onPaint: {
                        const ctx = getContext("2d")
                        ctx.clearRect(0, 0, width, height)
                        ctx.strokeStyle = stroke
                        ctx.lineWidth = 1.5
                        ctx.beginPath()
                        ctx.moveTo(4, 2)
                        ctx.lineTo(8, 6)
                        ctx.lineTo(4, 10)
                        ctx.stroke()
                    }
                }
            }
        }
    }
    ColumnLayout {
        id: body
        objectName: "sectionBody"
        visible: section.expanded
        opacity: section.expanded ? 1 : 0
        Behavior on opacity { enabled: section.expanded; NumberAnimation { duration: 120 } }
        Layout.fillWidth: true
        Layout.topMargin: 4
        Layout.bottomMargin: 16
        spacing: 8
    }
}
