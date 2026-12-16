import QtQuick
import QtQuick.Layouts

// Shot selection for the operator. It shows state and reports requests to its owner.
ColumnLayout {
    id: bar
    required property var colors
    required property string fontName
    required property var shotNames
    property string shotMode: ""
    property int activeShot: -1
    property bool tracking: true
    property bool ready: false
    // The owner shows statusText itself when the bar uses one row.
    property bool singleRow: false
    property string unavailableReason: "Start the camera and wait for live video."
    // Known before layout runs, so the owner can size the preview from it.
    readonly property real rowsHeight: singleRow ? 36 : 80
    readonly property bool held: ready && shotMode === "hold"
    readonly property bool compact: width < 620
    readonly property int selectedSegment: !ready || held ? -1 : shotMode === "preset" ? activeShot + 1 : 0
    readonly property string statusText: !ready ? unavailableReason
        : held ? "Shot held"
        : shotMode === "preset" ? "Preset active"
        : tracking ? "Automatic" : "Auto track is off. Showing the full wide shot."
    signal recallRequested(int slot)
    signal holdRequested()
    signal resumeRequested()
    signal saveRequested()

    spacing: 8

    component HoldButton: AppButton {
        colors: bar.colors
        fontName: bar.fontName
        text: bar.held ? "Resume tracking" : "Hold shot"
        tone: bar.held ? "primary" : "neutral"
        available: bar.ready
        disabledReason: bar.unavailableReason
        hoverHint: bar.held ? "Ctrl+R" : "Ctrl+H"
        onClicked: bar.held ? bar.resumeRequested() : bar.holdRequested()
    }

    component SaveButton: AppButton {
        colors: bar.colors
        fontName: bar.fontName
        text: "Save preset…"
        tone: "plain"
        available: bar.ready
        disabledReason: bar.unavailableReason
        onClicked: bar.saveRequested()
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        SegmentedControl {
            objectName: "shotSegments"
            Layout.fillWidth: true
            colors: bar.colors
            fontName: bar.fontName
            segments: ["Auto"].concat(bar.shotNames)
            hints: ["Ctrl+R", "Ctrl+1", "Ctrl+2", "Ctrl+3"]
            accessibleName: "Shot"
            prominent: true
            currentIndex: bar.selectedSegment
            available: bar.ready
            disabledReason: bar.unavailableReason
            onActivated: index => index === 0 ? bar.resumeRequested() : bar.recallRequested(index - 1)
        }
        HoldButton {
            objectName: "holdButton"
            visible: bar.singleRow || !bar.compact
            Layout.preferredWidth: 140
        }
        SaveButton { visible: bar.singleRow }
    }
    RowLayout {
        objectName: "shotStatusRow"
        visible: !bar.singleRow
        Layout.fillWidth: true
        spacing: 8
        Text {
            objectName: "shotStatus"
            Layout.fillWidth: true
            text: bar.statusText
            color: bar.colors.muted
            font.family: bar.fontName
            font.pixelSize: 13
            elide: Text.ElideRight
        }
        SaveButton { objectName: "savePresetButton" }
        HoldButton {
            objectName: "compactHoldButton"
            visible: bar.compact
        }
    }
}
