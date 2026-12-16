import QtQuick
import QtQuick.Window
import QtQuick.Layouts
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import CamTracker 1.0
import "Palettes.js" as Palettes

Window {
    id: studio
    width: 1230
    height: 820
    minimumWidth: 520
    minimumHeight: 560
    visible: true
    color: colors.canvas
    title: "Cam Subject Tracker"

    readonly property var colors: Palettes.get(appearance.theme)
    readonly property bool fullPreview: cameraInput.picking || cameraInput.editingZone
    readonly property bool directorReady: monitor.live && cameraInput.active
    readonly property string liveVideoHint: "Start the camera and wait for live video."
    readonly property bool updateAvailable: updates.state === UpdateState.Available
                                            || updates.state === UpdateState.Downloading
                                            || updates.state === UpdateState.Ready
    readonly property var shotNames: ["Wide Stage", "Pulpit", "Center Stage"]
    readonly property bool zoneSet: cameraInput.stageZone.width < .999 || cameraInput.stageZone.height < .999
    readonly property url appIcon: "qrc:/assets/app-icon.png"

    component Copy: Text {
        color: studio.colors.ink
        font.family: uiFont
        font.pixelSize: 14
    }

    component Detail: Copy {
        color: studio.colors.muted
        font.pixelSize: 13
        wrapMode: Text.WordWrap
    }

    component Heading: Copy {
        font.pixelSize: 15
        font.weight: Font.DemiBold
    }

    component FieldLabel: Copy {
        font.pixelSize: 13
        font.weight: Font.Medium
    }

    component Separator: Rectangle {
        Layout.fillWidth: true
        implicitHeight: 1
        color: studio.colors.line
    }

    component Panel: Rectangle {
        radius: 12
        border.color: studio.colors.line
        color: studio.colors.surface
    }

    component StatusPill: Rectangle {
        id: pill
        property string label
        property color tone: studio.colors.accent
        property color tint: studio.colors.ready
        color: tint
        radius: 12
        implicitWidth: pillContent.implicitWidth + 18
        implicitHeight: 26
        RowLayout {
            id: pillContent
            anchors.centerIn: parent
            spacing: 6
            Rectangle { implicitWidth: 6; implicitHeight: 6; radius: 3; color: pill.tone }
            Copy { text: pill.label; color: pill.tone; font.pixelSize: 12; font.weight: Font.Medium }
        }
    }

    component ButtonCursor: HoverHandler {
        enabled: parent.enabled
        cursorShape: Qt.PointingHandCursor
    }

    component Action: AppButton {
        colors: studio.colors
        fontName: uiFont
    }

    component Select: ComboBox {
        id: select
        hoverEnabled: true
        font.family: uiFont
        font.pixelSize: 13
        implicitHeight: 36
        leftPadding: 11
        rightPadding: 28
        ButtonCursor {}
        indicator: Canvas {
            x: select.width - width - 12
            y: (select.height - height) / 2
            width: 10
            height: 6
            onPaint: {
                const ctx = getContext("2d")
                ctx.clearRect(0, 0, width, height)
                ctx.strokeStyle = studio.colors.muted
                ctx.lineWidth = 1.5
                ctx.beginPath()
                ctx.moveTo(1, 1)
                ctx.lineTo(5, 5)
                ctx.lineTo(9, 1)
                ctx.stroke()
            }
        }
        contentItem: Text {
            text: select.displayText
            font: select.font
            color: select.enabled && select.currentIndex >= 0 ? studio.colors.ink : studio.colors.muted
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        background: Rectangle {
            radius: 6
            color: studio.colors.field
            border.color: select.visualFocus || select.popup.visible ? studio.colors.accent
                          : select.hovered && select.enabled ? studio.colors.strongLine : studio.colors.line
        }
        delegate: Component {
            ItemDelegate {
                id: option
                required property int index
                width: select.width - 8
                height: 34
                text: select.textAt(index)
                hoverEnabled: true
                highlighted: select.highlightedIndex === index
                leftPadding: 8
                rightPadding: 8
                ButtonCursor {}
                contentItem: Text {
                    text: option.text
                    font: select.font
                    color: option.index === select.currentIndex ? studio.colors.accent : studio.colors.ink
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                }
                background: Rectangle {
                    radius: 5
                    color: option.highlighted || option.hovered ? studio.colors.selected : "transparent"
                }
            }
        }
        popup: Popup {
            y: select.height + 4
            width: select.width
            padding: 4
            implicitHeight: contentItem.implicitHeight + 8
            contentItem: ListView {
                clip: true
                implicitHeight: Math.min(contentHeight, 218)
                model: select.popup.visible ? select.delegateModel : null
                currentIndex: select.highlightedIndex
                ScrollBar.vertical: ScrollBar {}
            }
            background: Rectangle { color: studio.colors.menu; radius: 8; border.color: studio.colors.line }
        }
    }

    component SettingSwitch: Switch {
        id: setting
        Layout.fillWidth: true
        hoverEnabled: true
        font.family: uiFont
        font.pixelSize: 13
        implicitHeight: 30
        padding: 0
        ButtonCursor {}
        contentItem: Text {
            text: setting.text
            font: setting.font
            color: setting.enabled ? studio.colors.ink : studio.colors.muted
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            rightPadding: 47
        }
        indicator: Rectangle {
            x: setting.width - width
            y: (setting.height - height) / 2
            implicitWidth: 35
            implicitHeight: 20
            radius: 10
            color: setting.checked && setting.enabled ? studio.colors.accent : studio.colors.toggleOff
            border.color: setting.visualFocus ? studio.colors.ink : "transparent"
            Rectangle {
                x: setting.checked ? parent.width - width - 3 : 3
                y: 3
                width: 14
                height: 14
                radius: 7
                color: setting.checked && setting.enabled ? studio.colors.primaryInk : studio.colors.toggleKnob
                Behavior on x { NumberAnimation { duration: 110 } }
            }
        }
    }

    component Segments: SegmentedControl {
        Layout.fillWidth: true
        colors: studio.colors
        fontName: uiFont
    }

    component FormPopup: Popup {
        padding: 18
        modal: true
        focus: true
        anchors.centerIn: Overlay.overlay
        width: Math.min(440, studio.width-32)
        background: Panel {}
        enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 120 } }
    }

    component FormField: TextField {
        id: field
        Layout.fillWidth: true
        implicitHeight: 36
        color: studio.colors.ink
        placeholderTextColor: studio.colors.muted
        font.family: uiFont
        font.pixelSize: 14
        leftPadding: 10
        background: Rectangle {
            radius: 6
            color: studio.colors.field
            border.color: field.activeFocus ? studio.colors.accent : studio.colors.line
        }
    }

    component QualitySlider: ColumnLayout {
        id: adjustment
        required property string label
        required property string control
        property bool signedValue: true
        Layout.fillWidth: true
        spacing: 3
        RowLayout {
            Layout.fillWidth: true
            FieldLabel { text: adjustment.label; Layout.fillWidth: true }
            Detail { text: (adjustment.signedValue && slider.value > 0 ? "+" : "") + Math.round(slider.value) }
        }
        Slider {
            id: slider
            Accessible.name: adjustment.label
            enabled: cameraInput.videoQuality.enabled
            Layout.fillWidth: true
            implicitHeight: 24
            from: adjustment.signedValue ? -100 : 0
            to: 100
            stepSize: 1
            value: cameraInput.videoQuality[adjustment.control] ?? 0
            onMoved: cameraInput.setVideoQuality(adjustment.control, Math.round(value))
            background: Rectangle {
                x: slider.leftPadding
                y: (slider.height-height)/2
                width: slider.availableWidth
                height: 4
                radius: 2
                color: studio.colors.line
                Rectangle {
                    x: adjustment.signedValue ? Math.min(slider.visualPosition,0.5) * parent.width : 0
                    width: (adjustment.signedValue ? Math.abs(slider.visualPosition-0.5) : slider.visualPosition)*parent.width
                    height: parent.height
                    radius: parent.radius
                    color: slider.enabled ? studio.colors.accent : studio.colors.muted
                }
            }
            handle: Rectangle {
                x: slider.leftPadding + slider.visualPosition * (slider.availableWidth-width)
                y: (slider.height-height)/2
                width: 14
                height: 14
                radius: 7
                color: slider.enabled ? studio.colors.accent : studio.colors.toggleOff
                border.color: slider.visualFocus ? studio.colors.ink : studio.colors.line
            }
        }
    }

    Popup {
        id: qualityPopup
        objectName: "videoQualityPopup"
        x: studio.width - width - 24
        y: Math.max(8,Math.min(78,studio.height-height-16))
        width: Math.min(330,studio.width-40)
        padding: 16
        focus: true
        background: Panel {}
        enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 120 } }
        contentItem: ColumnLayout {
            spacing: 7
            Heading { text: "Video quality" }
            SettingSwitch {
                text: "Apply adjustments"
                checked: cameraInput.videoQuality.enabled
                onToggled: cameraInput.setVideoQuality("enabled",checked)
            }
            QualitySlider { label: "Brightness"; control: "brightness" }
            QualitySlider { label: "Contrast"; control: "contrast" }
            QualitySlider { label: "Saturation"; control: "saturation" }
            QualitySlider { label: "Warmth"; control: "warmth" }
            QualitySlider { label: "Noise reduction"; control: "noiseReduction"; signedValue: false }
            QualitySlider { label: "Sharpness"; control: "sharpness"; signedValue: false }
            Detail {
                Layout.fillWidth: true
                text: "Adjustments apply to the virtual camera output. Noise reduction works best on still areas."
            }
            RowLayout {
                Layout.fillWidth: true
                Action { text: "Reset"; onClicked: cameraInput.resetVideoQuality() }
                Item { Layout.fillWidth: true }
                Action { text: "Done"; tone: "primary"; onClicked: qualityPopup.close() }
            }
        }
    }

    // Window shortcuts keep the same controls within reach during operation.
    Shortcut { sequence: "Ctrl+1"; enabled: studio.directorReady && !profilePopup.visible && !presetPopup.visible && !syncPopup.visible; onActivated: cameraInput.recallShot(0) }
    Shortcut { sequence: "Ctrl+2"; enabled: studio.directorReady && !profilePopup.visible && !presetPopup.visible && !syncPopup.visible; onActivated: cameraInput.recallShot(1) }
    Shortcut { sequence: "Ctrl+3"; enabled: studio.directorReady && !profilePopup.visible && !presetPopup.visible && !syncPopup.visible; onActivated: cameraInput.recallShot(2) }
    Shortcut { sequence: "Ctrl+H"; enabled: studio.directorReady && !profilePopup.visible && !presetPopup.visible && !syncPopup.visible; onActivated: cameraInput.holdShot() }
    Shortcut { sequence: "Ctrl+R"; enabled: studio.directorReady && !profilePopup.visible && !presetPopup.visible && !syncPopup.visible; onActivated: cameraInput.resumeTracking() }

    Shortcut {
        sequence: "Escape"
        enabled: studio.fullPreview && !cameraInput.selectionPending && !profilePopup.visible && !syncPopup.visible
                 && !qualityPopup.visible && !updatePopup.visible && !donatePopup.visible && !moreMenu.visible
        onActivated: studio.closeFullPreview()
    }

    FormPopup {
        id: profilePopup
        onOpened: profileField.forceActiveFocus()
        contentItem: ColumnLayout {
            spacing: 11
            Heading { text: "Save service profile" }
            Detail { Layout.fillWidth: true; text: "Save the current camera, tracking settings, stage zone, and shot presets under a name." }
            FormField {
                id: profileField
                placeholderText: "e.g. Sunday Service"
                maximumLength: 64
                Accessible.name: "Profile name"
                onAccepted: saveProfileButton.clicked()
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                Action { text: "Cancel"; onClicked: profilePopup.close() }
                Action {
                    id: saveProfileButton
                    tone: "primary"
                    available: profileField.text.trim().length > 0
                    disabledReason: "Enter a profile name first."
                    text: cameraInput.profiles.indexOf(profileField.text.trim()) >= 0 ? "Update profile" : "Save profile"
                    onClicked: {
                        if (!enabled) return
                        cameraInput.saveProfile(profileField.text)
                        profilePopup.close()
                    }
                }
            }
        }
    }

    FormPopup {
        id: presetPopup
        contentItem: ColumnLayout {
            spacing: 11
            Heading { text: "Save current shot" }
            Detail { Layout.fillWidth: true; text: "Choose which preset to replace with the current crop." }
            Select {
                id: targetPreset
                Layout.fillWidth: true
                model: studio.shotNames
                Accessible.name: "Preset to replace"
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                Action { text: "Cancel"; onClicked: presetPopup.close() }
                Action {
                    text: "Replace preset"
                    tone: "primary"
                    available: studio.directorReady
                    disabledReason: studio.liveVideoHint
                    onClicked: { cameraInput.saveShot(targetPreset.currentIndex); presetPopup.close() }
                }
            }
        }
    }

    FormPopup {
        id: syncPopup
        readonly property var offset: videoClap.text.length && audioClap.text.length
                                      ? cameraInput.audioOffset(Number(videoClap.text),Number(audioClap.text)) : undefined
        contentItem: ColumnLayout {
            spacing: 11
            Heading { text: "Audio sync check" }
            Detail {
                Layout.fillWidth: true
                text: "Record one clap in your streaming app. Enter the time when the hands touch, then open the recording to find the audio peak. You can also enter both times manually."
            }
            FieldLabel { text: "Video clap time (ms)" }
            FormField {
                id: videoClap
                placeholderText: "e.g. 1250"
                validator: IntValidator { bottom: 0 }
                inputMethodHints: Qt.ImhDigitsOnly
            }
            Action {
                text: cameraInput.syncBusy ? "Finding audio peak…" : "Find audio peak in recording…"
                tone: "secondary"
                available: videoClap.text.length > 0 && videoClap.acceptableInput && !cameraInput.syncBusy
                disabledReason: cameraInput.syncBusy ? "Wait for the audio analysis to finish." : "Enter a valid video clap time first."
                onClicked: syncFile.open()
            }
            Detail {
                Layout.fillWidth: true
                visible: cameraInput.syncStatus.length > 0
                text: cameraInput.syncStatus
            }
            FieldLabel { text: "Audio clap time (ms)" }
            FormField {
                id: audioClap
                placeholderText: "e.g. 1100"
                validator: IntValidator { bottom: 0 }
                inputMethodHints: Qt.ImhDigitsOnly
            }
            Heading {
                Layout.fillWidth: true
                visible: typeof syncPopup.offset === "number"
                color: studio.colors.accent
                text: visible ? "Sync offset  " + (syncPopup.offset > 0 ? "+" : "") + syncPopup.offset + " ms" : ""
            }
            Detail {
                Layout.fillWidth: true
                visible: videoClap.text.length > 0 && audioClap.text.length > 0
                text: typeof syncPopup.offset !== "number" ? "Enter valid times from the same clap."
                    : syncPopup.offset >= 0 ? "Set this delay on the microphone input in your streaming app."
                    : "If your streaming app supports negative audio offsets, enter this value. Otherwise delay the video by " + (-syncPopup.offset) + " ms."
            }
            Action { Layout.alignment: Qt.AlignRight; text: "Done"; onClicked: syncPopup.close() }
        }
    }
    FormPopup {
        id: updatePopup
        objectName: "updatePopup"
        contentItem: ColumnLayout {
            spacing: 11
            Heading { text: "App updates" }
            Detail { text: "Installed version " + appVersion }
            Detail {
                Layout.fillWidth: true
                visible: updates.message.length > 0
                text: updates.message
            }
            ProgressBar {
                Layout.fillWidth: true
                visible: updates.state === UpdateState.Downloading
                from: 0
                to: 100
                value: updates.progress
                Accessible.name: "Installer download progress"
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                Action { text: "Close"; onClicked: updatePopup.close() }
                Action {
                    tone: "primary"
                    available: updates.state !== UpdateState.Checking && updates.state !== UpdateState.Downloading
                    disabledReason: updates.state === UpdateState.Downloading ? "Wait for the download to finish."
                                                                              : "Wait for the update check to finish."
                    text: updates.state === UpdateState.Ready ? "Install update"
                          : updates.state === UpdateState.Available ? "Download update"
                          : updates.state === UpdateState.Downloading ? updates.progress + "%"
                          : updates.state === UpdateState.Checking ? "Checking…" : "Check for updates"
                    onClicked: {
                        if (updates.state === UpdateState.Ready) updates.install()
                        else if (updates.state === UpdateState.Available) updates.download()
                        else updates.check()
                    }
                }
            }
        }
    }
    FormPopup {
        id: donatePopup
        objectName: "donatePopup"
        property int selectedMethod: 0
        readonly property var methods: [
            { name: "Maya", image: "qrc:/assets/donate/maya.jpg" },
            { name: "GCash", image: "qrc:/assets/donate/gcash.jpg" },
            { name: "MariBank", image: "qrc:/assets/donate/maribank.jpg" }
        ]
        readonly property url internationalLink: "https://buymeacoffee.com/rommelcuneta"

        contentItem: ColumnLayout {
            spacing: 12
            Heading { text: "Donate" }
            Detail { Layout.fillWidth: true; text: "Choose a payment app, then scan its QR code." }
            RowLayout {
                Layout.fillWidth: true
                Repeater {
                    model: donatePopup.methods
                    Action {
                        required property int index
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        Layout.minimumWidth: 0
                        text: modelData.name
                        tone: donatePopup.selectedMethod === index ? "primary" : "secondary"
                        onClicked: donatePopup.selectedMethod = index
                    }
                }
            }
            Image {
                objectName: "donationQr"
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: Math.min(280, donatePopup.availableWidth)
                Layout.preferredHeight: Layout.preferredWidth
                fillMode: Image.PreserveAspectFit
                smooth: false
                source: donatePopup.methods[donatePopup.selectedMethod].image
                Accessible.name: donatePopup.methods[donatePopup.selectedMethod].name + " donation QR code"
            }
            Separator {}
            RowLayout {
                Layout.fillWidth: true
                Detail { Layout.fillWidth: true; text: "International donations" }
                Action {
                    text: "Buy Me a Coffee"
                    tone: "secondary"
                    onClicked: Qt.openUrlExternally(donatePopup.internationalLink)
                }
            }
        }
    }
    FileDialog {
        id: syncFile
        title: "Select a recording"
        nameFilters: ["MP4 and MOV recordings (*.mp4 *.mov *.m4v)", "All files (*)"]
        onAccepted: cameraInput.scanAudioClap(selectedFile,Number(videoClap.text))
    }
    Connections {
        target: cameraInput
        function onAudioClapFound(milliseconds) { audioClap.text = String(milliseconds) }
    }

    readonly property bool receivingVideo: monitor.outputConnected && monitor.live
    readonly property string pickingHint: cameraInput.editingZone ? "Drag around the part of the stage to track."
        : cameraInput.selectionPending ? "Locking selected person…"
        : cameraInput.pickerNotice || (cameraInput.picking ? "Click the person you want to follow." : "")
    readonly property bool cameraActive: cameraInput.active

    onCameraActiveChanged: if (!cameraActive) inputSection.expanded = true
    onFullPreviewChanged: if (fullPreview) page.contentItem.contentY = 0

    function closeFullPreview() {
        cameraInput.picking = false
        cameraInput.editingZone = false
    }

    function chooseCamera() {
        inputSection.expanded = true
        // The section needs one layout pass before its position is known.
        Qt.callLater(() => {
            if (page.wide) {
                const limit = Math.max(0, panelScroll.contentHeight - panelScroll.height)
                panelScroll.contentItem.contentY = Math.min(limit, inputSection.y)
            } else {
                const limit = Math.max(0, page.contentHeight - page.height)
                page.contentItem.contentY = Math.min(limit, sidePanel.y + inputSection.y)
            }
            cameraMenu.forceActiveFocus(Qt.TabFocusReason)
            if (cameraMenu.count > 0) cameraMenu.popup.open()
            else cameraInput.refresh()
        })
    }

    MoreMenu {
        id: moreMenu
        objectName: "moreMenu"
        colors: studio.colors
        fontName: uiFont
        theme: appearance.theme
        patternRunning: monitor.publishing
        patternAvailable: !cameraInput.active && (monitor.publishing || !monitor.live)
        details: "Version " + appVersion + "\n" + systemName + "\n" + graphicsName
        onPatternToggled: monitor.togglePattern()
        onThemeSelected: theme => appearance.theme = theme
        onUpdatesRequested: {
            updatePopup.open()
            if (!studio.updateAvailable) updates.check()
        }
        onDonateRequested: donatePopup.open()
        onCreditRequested: Qt.openUrlExternally("https://rommelcuneta.com/")
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 52
            color: studio.colors.canvas
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 20
                spacing: 12
                Image {
                    Layout.preferredWidth: 32
                    Layout.preferredHeight: 32
                    source: studio.appIcon
                    sourceSize: Qt.size(64, 64)
                }
                Heading {
                    text: "Cam Subject Tracker"
                    font.pixelSize: 18
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    elide: Text.ElideRight
                }
                StatusPill {
                    objectName: "outputBadge"
                    readonly property bool needsAttention: !monitor.registered || monitor.outputConnected
                    label: studio.receivingVideo ? "Output connected"
                           : monitor.outputConnected ? "Output on standby"
                           : monitor.registered ? "Output disconnected" : "Virtual camera unavailable"
                    tone: studio.receivingVideo ? studio.colors.accent : needsAttention ? studio.colors.warning : studio.colors.muted
                    tint: studio.receivingVideo ? studio.colors.ready : needsAttention ? studio.colors.caution : studio.colors.neutral
                }
                Action {
                    id: moreButton
                    objectName: "moreButton"
                    tone: "plain"
                    Layout.preferredWidth: 36
                    accessibleName: "More options"
                    hoverHint: moreMenu.visible ? "" : "More options"
                    onClicked: moreMenu.popup(moreButton, moreButton.width - moreMenu.width, moreButton.height + 4)
                    Row {
                        anchors.centerIn: parent
                        spacing: 3
                        Repeater {
                            model: 3
                            Rectangle { width: 4; height: 4; radius: 2; color: studio.colors.ink }
                        }
                    }
                }
            }
        }
        // The header needs an edge only when content scrolls under it.
        Separator { opacity: page.contentItem.contentY > 0 ? 1 : 0 }

        Rectangle {
            Layout.fillWidth: true
            visible: studio.updateAvailable
            implicitHeight: 52
            color: studio.colors.surface
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 20
                FieldLabel { Layout.fillWidth: true; text: "Update available · v" + updates.version }
                Action {
                    text: updates.state === UpdateState.Ready ? "Installer ready…" : "View update…"
                    tone: "primary"
                    onClicked: updatePopup.open()
                }
            }
        }

        // Wide windows pin the console and scroll only the side panel.
        // Narrow windows stack both and scroll the page.
        ScrollView {
            id: page
            readonly property bool wide: availableWidth - 40 >= 850
            // With enough width, the shot controls fit on one row and leave more height for the preview.
            readonly property bool roomy: availableWidth >= 1180
            readonly property real topGap: studio.updateAvailable ? 16 : 8
            readonly property real columnHeight: height - topGap - 20
            readonly property real maxConsoleWidth: availableWidth - 40 - (wide ? 340 : 0)
            readonly property real controlsHeight: stageStatus.Layout.preferredHeight + shotBar.rowsHeight + 24
                                                   + (outputMessage.visible ? outputMessage.implicitHeight + 12 : 0)
            // Stacked windows leave 44 px so the next panel shows below the console.
            readonly property real spareHeight: columnHeight - controlsHeight - (wide ? 0 : 44)
            // The 2 px border sits outside the 16:9 picture.
            readonly property real stageWidth: Math.min(maxConsoleWidth, Math.max(90, spareHeight - 4) * 16 / 9 + 4)
            // Side by side, the console is as wide as the preview and the panel takes the rest.
            readonly property real consoleWidth: wide ? Math.max(stageWidth, Math.min(480, maxConsoleWidth)) : maxConsoleWidth
            readonly property real panelWidth: wide ? Math.min(480, availableWidth - 60 - consoleWidth) : availableWidth - 40
            readonly property real leftEdge: wide ? (availableWidth - consoleWidth - panelWidth - 20) / 2 : 20
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth
            contentHeight: wide ? height : sidePanel.y + sidePanel.height + 20
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

            Item {
                width: page.availableWidth
                height: page.contentHeight

                ColumnLayout {
                    id: consoleColumn
                    x: page.leftEdge
                    y: page.topGap
                    width: page.consoleWidth
                    spacing: 12

                    Item {
                        Layout.fillWidth: true
                        implicitHeight: (page.stageWidth - 4) * 9 / 16 + 4

                        Rectangle {
                            id: stage
                            objectName: "stage"
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: page.stageWidth
                            height: parent.height
                            color: studio.colors.stage
                            radius: 4
                            // Tally light: the border shows when another app is using the output.
                            border.width: monitor.outputConnected ? 2 : 1
                            border.color: studio.receivingVideo ? studio.colors.accent
                                          : monitor.outputConnected ? studio.colors.warning : studio.colors.line

                            OutputMonitor {
                                id: monitor
                                objectName: "monitor"
                                anchors.fill: parent
                                anchors.margins: 2
                                opacity: live && !studio.fullPreview ? 1 : 0
                                Behavior on opacity { NumberAnimation { duration: 120 } }
                            }
                            OutputMonitor {
                                id: selectionMonitor
                                selectionPreview: true
                                anchors.fill: monitor
                                visible: studio.fullPreview
                                opacity: live ? 1 : 0
                                Behavior on opacity { NumberAnimation { duration: 120 } }
                            }
                            Item {
                                anchors.fill: monitor
                                Repeater {
                                    // Keep delegates alive as detections refresh so a box
                                    // can still receive the click that started on it.
                                    model: cameraInput.subjectCapacity
                                    SubjectBox {
                                        required property int index
                                        detection: !cameraInput.editingZone && cameraInput.active && cameraInput.tracking &&
                                                   (cameraInput.picking ? selectionMonitor.live : monitor.live)
                                                   ? (cameraInput.boxes[index] || null) : null
                                        enabled: !cameraInput.selectionPending
                                        accent: studio.colors.accent
                                        warning: studio.colors.warning
                                        outline: studio.colors.canvas
                                        showNumber: cameraInput.picking
                                        onSubjectSelected: (frame,index) => cameraInput.lockPerson(frame,index)
                                    }
                                }
                            }
                            StageZoneEditor {
                                anchors.fill: monitor
                                visible: cameraInput.editingZone && selectionMonitor.live
                                viewport: cameraInput.previewViewport
                                zone: cameraInput.stageZone
                                stroke: studio.colors.accent
                                onZoneSelected: area => cameraInput.setStageZone(area)
                            }

                            ColumnLayout {
                                anchors.centerIn: parent
                                width: Math.min(parent.width - 32, 360)
                                visible: studio.fullPreview ? !selectionMonitor.live : !monitor.live
                                spacing: 8
                                Image {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.preferredWidth: 48
                                    Layout.preferredHeight: 48
                                    source: studio.appIcon
                                    sourceSize: Qt.size(96, 96)
                                }
                                Heading {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: studio.fullPreview ? "Opening full-frame preview"
                                          : cameraInput.active ? "Waiting for camera" : "No video input"
                                }
                                Detail {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: studio.fullPreview ? "" : cameraInput.active ? cameraInput.status
                                          : cameraInput.preferred ? "The camera is stopped." : "Choose a camera to start."
                                    visible: text.length > 0
                                }
                                RowLayout {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.topMargin: 8
                                    visible: !studio.fullPreview && !cameraInput.active
                                    spacing: 8
                                    Action {
                                        objectName: "startCameraButton"
                                        text: cameraInput.preferred ? "Reconnect camera" : "Choose camera"
                                        tone: "primary"
                                        available: !monitor.publishing
                                        disabledReason: "Stop the test pattern first."
                                        onClicked: cameraInput.preferred ? cameraInput.reconnect() : studio.chooseCamera()
                                    }
                                    Action {
                                        objectName: "startPatternButton"
                                        text: "Start test pattern"
                                        available: moreMenu.patternAvailable && !monitor.publishing
                                        disabledReason: "Wait for the current video feed to stop."
                                        onClicked: monitor.togglePattern()
                                    }
                                }
                            }
                        }
                    }

                    RowLayout {
                        id: stageStatus
                        Layout.fillWidth: true
                        // Room for the stop button, so the preview keeps its size when a pattern starts.
                        Layout.preferredHeight: 36
                        spacing: 12
                        StatusPill {
                            label: studio.fullPreview ? "Local full-frame preview"
                                   : monitor.live ? (cameraInput.active ? "Live" : "Test pattern") : "Standby"
                            tone: monitor.live ? studio.colors.accent : studio.colors.muted
                            tint: monitor.live ? studio.colors.ready : studio.colors.neutral
                        }
                        Detail {
                            Layout.fillWidth: true
                            wrapMode: Text.NoWrap
                            elide: Text.ElideRight
                            text: studio.pickingHint || "1920 × 1080 · 30 fps"
                                  + (monitor.live && cameraInput.active ? " · " + cameraInput.appliedZoom.toFixed(2) + "× zoom" : "")
                        }
                        Detail {
                            visible: page.roomy && !studio.pickingHint && !monitor.publishing
                            wrapMode: Text.NoWrap
                            text: shotBar.statusText
                        }
                        Action {
                            visible: studio.fullPreview
                            text: "Cancel"
                            hoverHint: "Esc"
                            available: !cameraInput.selectionPending
                            disabledReason: "Wait for the subject selection to finish."
                            onClicked: studio.closeFullPreview()
                        }
                        Action {
                            objectName: "stopPatternButton"
                            visible: monitor.publishing
                            text: "Stop test pattern"
                            tone: "danger"
                            onClicked: monitor.togglePattern()
                        }
                    }
                    Detail {
                        id: outputMessage
                        Layout.fillWidth: true
                        color: studio.colors.warning
                        wrapMode: Text.NoWrap
                        elide: Text.ElideRight
                        text: monitor.message
                        visible: text.length > 0
                    }
                    ShotBar {
                        id: shotBar
                        objectName: "shotBar"
                        Layout.fillWidth: true
                        colors: studio.colors
                        fontName: uiFont
                        shotNames: studio.shotNames
                        singleRow: page.roomy
                        shotMode: cameraInput.shotMode
                        activeShot: cameraInput.activeShot
                        tracking: cameraInput.tracking
                        ready: studio.directorReady
                        unavailableReason: studio.liveVideoHint
                        onRecallRequested: slot => cameraInput.recallShot(slot)
                        onHoldRequested: cameraInput.holdShot()
                        onResumeRequested: cameraInput.resumeTracking()
                        onSaveRequested: presetPopup.open()
                    }
                }

                Panel {
                    id: sidePanel
                    objectName: "sidePanel"
                    border.width: 0
                    x: page.wide ? page.leftEdge + page.consoleWidth + 20 : 20
                    y: page.wide ? page.topGap : consoleColumn.y + consoleColumn.implicitHeight + 20
                    width: page.panelWidth
                    height: page.wide ? Math.min(page.columnHeight, panelScroll.contentHeight + 2)
                                      : panelScroll.contentHeight + 2

                    ScrollView {
                        id: panelScroll
                        anchors.fill: parent
                        anchors.margins: 1
                        clip: true
                        contentWidth: availableWidth
                        contentHeight: sections.implicitHeight + 24
                        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                        // In stacked windows the wheel belongs to the page.
                        wheelEnabled: page.wide

                        Item {
                            width: panelScroll.availableWidth
                            height: panelScroll.contentHeight

                            ColumnLayout {
                                id: sections
                                x: 16
                                y: 16
                                width: parent.width - 32
                                spacing: 0

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.bottomMargin: 16
                                    spacing: 8
                                    Heading { text: "Tracking" }
                                    SettingSwitch {
                                        text: "Auto track"
                                        checked: cameraInput.tracking
                                        onToggled: cameraInput.tracking = checked
                                    }
                                    Detail {
                                        Layout.fillWidth: true
                                        text: cameraInput.pickerNotice || (cameraInput.active && cameraInput.trackingStatus
                                                                           ? cameraInput.trackingStatus : "Lock onto one person in a group.")
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8
                                        Action {
                                            objectName: "selectSubjectButton"
                                            text: cameraInput.picking ? "Cancel"
                                                  : cameraInput.subjectLocked ? "Change subject" : "Select subject"
                                            tone: cameraInput.picking ? "neutral" : "primary"
                                            available: studio.directorReady && cameraInput.tracking &&
                                                       !cameraInput.selectionPending && !cameraInput.editingZone
                                            disabledReason: cameraInput.editingZone ? "Finish editing the stage zone first."
                                                          : cameraInput.selectionPending ? "Wait for the subject selection to finish."
                                                          : studio.directorReady ? "Turn on Auto track first." : studio.liveVideoHint
                                            onClicked: cameraInput.picking = !cameraInput.picking
                                        }
                                        Action {
                                            text: "Unlock subject"
                                            visible: cameraInput.subjectLocked && !cameraInput.picking
                                            onClicked: cameraInput.resetSubject()
                                        }
                                    }
                                    FieldLabel { text: "Framing"; color: studio.colors.muted; Layout.topMargin: 4 }
                                    Segments {
                                        readonly property var zooms: [1.25, 1.65, 2.0]
                                        accessibleName: "Framing"
                                        segments: ["Wide", "Medium", "Close"]
                                        currentIndex: Math.max(0, zooms.indexOf(cameraInput.maxZoom))
                                        available: cameraInput.tracking
                                        disabledReason: "Turn on Auto track first."
                                        onActivated: index => cameraInput.maxZoom = zooms[index]
                                    }
                                }

                                PanelSection {
                                    objectName: "trackingOptions"
                                    Layout.fillWidth: true
                                    colors: studio.colors
                                    fontName: uiFont
                                    title: "Tracking options"
                                    summary: studio.zoneSet ? "Stage zone on" : ""

                                    SettingSwitch {
                                        text: "Center subject"
                                        checked: cameraInput.centerSubject
                                        enabled: cameraInput.tracking
                                        onToggled: cameraInput.centerSubject = checked
                                    }
                                    FieldLabel { text: "Movement threshold"; color: studio.colors.muted; Layout.topMargin: 4 }
                                    Segments {
                                        readonly property var thresholds: [0.65, 1.0, 1.40]
                                        readonly property string hint: "Higher thresholds ignore more movement before reframing."
                                        accessibleName: "Movement threshold"
                                        segments: ["Low", "Medium", "High"]
                                        hints: [hint, hint, hint]
                                        currentIndex: Math.max(0, thresholds.indexOf(cameraInput.movementThreshold))
                                        available: cameraInput.tracking
                                        disabledReason: "Turn on Auto track first."
                                        onActivated: index => cameraInput.movementThreshold = thresholds[index]
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        Layout.topMargin: 4
                                        spacing: 8
                                        FieldLabel { text: "Stage zone"; color: studio.colors.muted; Layout.fillWidth: true }
                                        Action {
                                            text: cameraInput.editingZone ? "Cancel" : "Edit zone"
                                            available: studio.directorReady && !cameraInput.picking
                                            disabledReason: cameraInput.picking ? "Close the subject picker to edit the stage zone."
                                                                               : studio.liveVideoHint
                                            onClicked: cameraInput.editingZone = !cameraInput.editingZone
                                        }
                                        Action {
                                            text: "Clear"
                                            tone: "plain"
                                            visible: studio.zoneSet
                                            onClicked: cameraInput.clearStageZone()
                                        }
                                    }
                                }

                                PanelSection {
                                    id: inputSection
                                    objectName: "inputSection"
                                    Layout.fillWidth: true
                                    colors: studio.colors
                                    fontName: uiFont
                                    title: "Input"
                                    summary: cameraMenu.currentIndex >= 0 ? cameraMenu.currentText : "No camera"
                                    Component.onCompleted: expanded = !cameraInput.active

                                    FieldLabel { text: "Camera"; color: studio.colors.muted }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 4
                                        Select {
                                            id: cameraMenu
                                            objectName: "cameraMenu"
                                            Layout.fillWidth: true
                                            Accessible.name: "Input camera"
                                            model: cameraInput.devices
                                            textRole: "name"
                                            valueRole: "link"
                                            currentIndex: model.findIndex(device => device.link === cameraInput.preferred)
                                            displayText: currentIndex >= 0 ? currentText : "Choose a camera"
                                            enabled: !monitor.publishing
                                            onActivated: cameraInput.selectCamera(currentValue)
                                        }
                                        Action { text: "Refresh"; tone: "plain"; onClicked: cameraInput.refresh() }
                                    }
                                    FieldLabel {
                                        visible: cameraInput.active
                                        text: "Input format"
                                        color: studio.colors.muted
                                        Layout.topMargin: 4
                                    }
                                    Select {
                                        visible: cameraInput.active
                                        Layout.fillWidth: true
                                        Accessible.name: "Input format"
                                        model: [{id:"auto", name:"Automatic format"}].concat(cameraInput.modes)
                                        textRole: "name"
                                        valueRole: "id"
                                        currentIndex: Math.max(0, model.findIndex(mode => mode.id === cameraInput.mode))
                                        onActivated: cameraInput.selectMode(currentValue)
                                    }
                                    // A stopped camera starts from the preview instead.
                                    RowLayout {
                                        visible: cameraInput.active
                                        Layout.fillWidth: true
                                        Layout.topMargin: 4
                                        spacing: 8
                                        Action { text: "Reconnect"; onClicked: cameraInput.reconnect() }
                                        Action { text: "Stop"; tone: "danger"; onClicked: cameraInput.stop() }
                                    }
                                    SettingSwitch {
                                        text: "Auto reconnect"
                                        checked: cameraInput.automatic
                                        onToggled: cameraInput.automatic = checked
                                    }
                                    Detail {
                                        Layout.fillWidth: true
                                        visible: cameraInput.active && !monitor.live
                                        text: cameraInput.status
                                    }
                                    Action { text: "Video quality…"; onClicked: qualityPopup.open() }
                                }

                                PanelSection {
                                    Layout.fillWidth: true
                                    colors: studio.colors
                                    fontName: uiFont
                                    objectName: "profilesSection"
                                    title: "Profiles & shortcuts"
                                    summary: cameraInput.profileName

                                    FieldLabel { text: "Service profile"; color: studio.colors.muted }
                                    Detail {
                                        Layout.fillWidth: true
                                        visible: cameraInput.profiles.length === 0
                                        text: "Save your camera, tracking settings and shot presets to bring them back in one step."
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8
                                        Select {
                                            Layout.fillWidth: true
                                            visible: model.length > 0
                                            model: cameraInput.profiles
                                            currentIndex: model.indexOf(cameraInput.profileName)
                                            displayText: currentIndex >= 0 ? currentText : "Choose a profile"
                                            Accessible.name: "Service profile"
                                            enabled: !monitor.publishing
                                            onActivated: index => cameraInput.loadProfile(textAt(index))
                                        }
                                        Action {
                                            text: "Save profile…"
                                            onClicked: { profileField.text = cameraInput.profileName; profilePopup.open() }
                                        }
                                    }
                                    Detail { Layout.fillWidth: true; text: cameraInput.directorMessage; visible: text.length > 0 }
                                    FieldLabel { text: "Shot shortcuts"; color: studio.colors.muted; Layout.topMargin: 8 }
                                    ShortcutList {
                                        Layout.fillWidth: true
                                        colors: studio.colors
                                        fontName: uiFont
                                        global: directorHotkeys.enabled
                                        shortcuts: [{ name: "Auto", key: "R" }]
                                                   .concat(studio.shotNames.map((name, index) => ({ name: name, key: String(index + 1) })))
                                                   .concat([{ name: "Hold shot", key: "H" }])
                                    }
                                    SettingSwitch {
                                        Layout.topMargin: 4
                                        text: "Use shortcuts in other apps"
                                        checked: directorHotkeys.enabled
                                        onToggled: {
                                            directorHotkeys.enabled = checked
                                            checked = Qt.binding(() => directorHotkeys.enabled)
                                        }
                                    }
                                    Detail {
                                        Layout.fillWidth: true
                                        visible: directorHotkeys.status.length === 0
                                        text: directorHotkeys.enabled ? "In this app, Ctrl without Alt works too."
                                                                      : "Adds Alt to each shortcut, so you can change shots while another app is in front."
                                    }
                                    Detail {
                                        Layout.fillWidth: true
                                        text: directorHotkeys.status
                                        visible: text.length > 0
                                    }
                                }

                                PanelSection {
                                    Layout.fillWidth: true
                                    colors: studio.colors
                                    fontName: uiFont
                                    title: "Streaming setup"

                                    FieldLabel { text: "Virtual camera" }
                                    Detail {
                                        Layout.fillWidth: true
                                        text: monitor.registered
                                              ? "In your streaming app, select Cam Subject Tracker Camera as the video source."
                                              : "Install the x64 MSI to register Cam Subject Tracker Camera."
                                    }
                                    FieldLabel { text: "Camera audio"; Layout.topMargin: 4 }
                                    Detail {
                                        Layout.fillWidth: true
                                        text: cameraInput.audioInputs.length
                                              ? "Add a separate audio input in your streaming app and choose " + cameraInput.audioInputs.join(" or ") + "."
                                              : "Add your camera microphone or capture card as a separate audio input in your streaming app."
                                    }
                                    Action { text: "Check audio sync…"; onClicked: syncPopup.open() }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
