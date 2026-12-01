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
        font.pixelSize: 16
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
        property bool showDisabledHover: false
        enabled: parent.enabled || showDisabledHover
        cursorShape: parent.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
    }

    component Action: Button {
        id: button
        property bool primary: false
        property string hoverHint: ""
        property string disabledReason: "This action is temporarily unavailable."
        readonly property bool disabledHovered: !enabled && actionHover.hovered
        hoverEnabled: true
        font.family: uiFont
        font.pixelSize: 13
        font.weight: Font.DemiBold
        implicitHeight: 36
        leftPadding: 13
        rightPadding: 13
        ButtonCursor { id: actionHover; showDisabledHover: true }
        ToolTip.visible: actionHover.hovered && ToolTip.text.length > 0
        ToolTip.text: enabled ? hoverHint : disabledReason
        ToolTip.delay: 400
        ToolTip.timeout: 5000
        contentItem: Text {
            text: button.text
            font: button.font
            color: !button.enabled ? studio.colors.muted : button.primary ? studio.colors.primaryInk : studio.colors.ink
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        background: Rectangle {
            radius: 7
            color: !button.enabled ? (button.disabledHovered ? studio.colors.surface : studio.colors.field) : button.primary
                   ? (button.down ? studio.colors.primaryPressed : button.hovered ? studio.colors.primaryHover : studio.colors.accent)
                   : (button.down ? studio.colors.pressed : button.hovered ? studio.colors.hover : studio.colors.surface)
            border.color: button.disabledHovered ? studio.colors.strongLine : button.visualFocus ? studio.colors.accent
                          : button.primary && button.enabled ? color : studio.colors.line
        }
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
            radius: 7
            color: studio.colors.field
            border.color: select.visualFocus || select.popup.visible ? studio.colors.accent
                          : select.hovered && select.enabled ? studio.colors.strongLine : studio.colors.line
        }
        delegate: ItemDelegate {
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

    component Metric: ColumnLayout {
        property string label
        property string value
        spacing: 3
        Detail { text: parent.label; font.pixelSize: 11 }
        FieldLabel { text: parent.value }
    }

    component FormPopup: Popup {
        padding: 18
        modal: true
        focus: true
        anchors.centerIn: Overlay.overlay
        width: Math.min(440, studio.width-32)
        background: Panel {}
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
            radius: 7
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
                Action { text: "Done"; primary: true; onClicked: qualityPopup.close() }
            }
        }
    }

    // Window shortcuts keep the same controls within reach during operation.
    Shortcut { sequence: "Ctrl+1"; enabled: studio.directorReady && !profilePopup.visible && !presetPopup.visible && !syncPopup.visible; onActivated: cameraInput.recallShot(0) }
    Shortcut { sequence: "Ctrl+2"; enabled: studio.directorReady && !profilePopup.visible && !presetPopup.visible && !syncPopup.visible; onActivated: cameraInput.recallShot(1) }
    Shortcut { sequence: "Ctrl+3"; enabled: studio.directorReady && !profilePopup.visible && !presetPopup.visible && !syncPopup.visible; onActivated: cameraInput.recallShot(2) }
    Shortcut { sequence: "Ctrl+H"; enabled: studio.directorReady && !profilePopup.visible && !presetPopup.visible && !syncPopup.visible; onActivated: cameraInput.holdShot() }
    Shortcut { sequence: "Ctrl+R"; enabled: studio.directorReady && !profilePopup.visible && !presetPopup.visible && !syncPopup.visible; onActivated: cameraInput.resumeTracking() }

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
                    primary: true
                    enabled: profileField.text.trim().length > 0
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
                    primary: true
                    enabled: studio.directorReady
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
                enabled: videoClap.text.length > 0 && videoClap.acceptableInput && !cameraInput.syncBusy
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
                    primary: true
                    enabled: updates.state !== UpdateState.Checking && updates.state !== UpdateState.Downloading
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
                        primary: donatePopup.selectedMethod === index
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

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 66
            color: studio.colors.header
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 24
                anchors.rightMargin: 24
                spacing: 11
                Image {
                    Layout.preferredWidth: 34
                    Layout.preferredHeight: 34
                    source: studio.appIcon
                    sourceSize: Qt.size(68, 68)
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
                    readonly property bool receivingVideo: monitor.outputConnected && monitor.live
                    readonly property bool needsAttention: !monitor.registered || monitor.outputConnected
                    label: receivingVideo ? "Output connected"
                           : monitor.outputConnected ? "Output on standby"
                           : monitor.registered ? "Output disconnected" : "Virtual camera unavailable"
                    tone: receivingVideo ? studio.colors.accent : needsAttention ? studio.colors.warning : studio.colors.muted
                    tint: receivingVideo ? studio.colors.ready : needsAttention ? studio.colors.caution : studio.colors.neutral
                }
                Select {
                    objectName: "themeMenu"
                    Layout.preferredWidth: studio.width < 760 ? 108 : 132
                    Accessible.name: "App theme"
                    model: [{label:"Slate Dark", id:"slate"}, {label:"Midnight", id:"midnight"},
                            {label:"Light", id:"light"}, {label:"Warm Light", id:"warm"}]
                    textRole: "label"
                    valueRole: "id"
                    currentIndex: model.findIndex(option => option.id === appearance.theme)
                    onActivated: index => appearance.theme = valueAt(index)
                    ToolTip.visible: hovered
                    ToolTip.text: "App theme"
                }
            }
        }
        Separator {}

        Rectangle {
            Layout.fillWidth: true
            visible: studio.updateAvailable
            implicitHeight: 54
            color: studio.colors.surface
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 24
                anchors.rightMargin: 24
                FieldLabel { Layout.fillWidth: true; text: "Update available · v" + updates.version }
                Action {
                    text: updates.state === UpdateState.Ready ? "Installer ready…" : "View update…"
                    onClicked: updatePopup.open()
                }
            }
        }

        ScrollView {
            id: scroll
            Layout.fillHeight: true
            Layout.fillWidth: true
            clip: true
            contentWidth: availableWidth
            contentHeight: workspace.implicitHeight + 44
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ScrollBar.vertical.policy: ScrollBar.AsNeeded
            Item {
                width: scroll.availableWidth
                implicitHeight: workspace.implicitHeight + 44
                GridLayout {
                    id: workspace
                    readonly property bool wide: width >= 850
                    x: 24
                    y: 22
                    width: Math.max(0, parent.width - 48)
                    columns: wide ? 2 : 1
                    columnSpacing: 18
                    rowSpacing: 18

                    ColumnLayout {
                        Layout.row: 0
                        Layout.column: 0
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        Layout.minimumWidth: 0
                        spacing: 16

                        Panel {
                            Layout.fillWidth: true
                            implicitHeight: previewColumn.implicitHeight + 32
                            ColumnLayout {
                                id: previewColumn
                                anchors.fill: parent
                                anchors.margins: 16
                                spacing: 13
                                RowLayout {
                                    Layout.fillWidth: true
                                    Heading { text: cameraInput.editingZone ? "Edit stage zone" : cameraInput.picking ? "Select subject" : "Output preview"; Layout.fillWidth: true }
                                    StatusPill {
                                        label: studio.fullPreview ? "Local full-frame preview"
                                               : monitor.live ? (cameraInput.active ? "Live" : "Test pattern") : "Standby"
                                        tone: monitor.live ? studio.colors.accent : studio.colors.muted
                                        tint: monitor.live ? studio.colors.ready : studio.colors.neutral
                                    }
                                }
                                Rectangle {
                                    id: stage
                                    Layout.fillWidth: true
                                    implicitHeight: width * 9/16
                                    color: studio.colors.stage
                                    radius: 8
                                    border.color: studio.colors.line
                                    clip: true

                                    OutputMonitor {
                                        id: monitor
                                        objectName: "monitor"
                                        anchors.fill: parent
                                        anchors.margins: 1
                                        opacity: live && !studio.fullPreview ? 1 : 0
                                    }
                                    OutputMonitor {
                                        id: selectionMonitor
                                        selectionPreview: true
                                        anchors.fill: monitor
                                        visible: studio.fullPreview
                                        opacity: live ? 1 : 0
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
                                        width: Math.min(parent.width - 32, 310)
                                        visible: studio.fullPreview ? !selectionMonitor.live : !monitor.live
                                        spacing: 8
                                        Image {
                                            Layout.alignment: Qt.AlignHCenter
                                            Layout.preferredWidth: 54
                                            Layout.preferredHeight: 54
                                            source: studio.appIcon
                                            sourceSize: Qt.size(108,108)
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
                                                  : "Choose a camera in Input or start the test pattern."
                                            visible: text.length > 0
                                        }
                                    }
                                }
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 15
                                    Metric { label: "Output"; value: "1920 × 1080" }
                                    Metric { label: "Frame rate"; value: "30 fps" }
                                    Metric {
                                        label: "Zoom"
                                        value: monitor.live && cameraInput.active ? cameraInput.appliedZoom.toFixed(2) + "×" : "—"
                                    }
                                    Item { Layout.fillWidth: true }
                                    Action {
                                        objectName: "patternButton"
                                        primary: !monitor.publishing
                                        enabled: !cameraInput.active && (monitor.publishing || !monitor.live)
                                        disabledReason: cameraInput.active ? "Stop the camera to start the test pattern."
                                                                           : "Wait for the current video feed to stop."
                                        text: monitor.publishing ? "Stop test pattern" : "Start test pattern"
                                        onClicked: monitor.togglePattern()
                                    }
                                }
                                Detail {
                                    Layout.fillWidth: true
                                    color: studio.colors.warning
                                    text: monitor.message
                                    visible: text.length > 0
                                }
                            }
                        }
                        Panel {
                            Layout.fillWidth: true
                            implicitHeight: director.implicitHeight + 32
                            ColumnLayout {
                                id: director
                                anchors.fill: parent
                                anchors.margins: 16
                                spacing: 10
                                RowLayout {
                                    Layout.fillWidth: true
                                    Heading { text: "Shot controls"; Layout.fillWidth: true }
                                    Detail {
                                        text: cameraInput.shotMode === "hold" ? "Shot held"
                                              : cameraInput.shotMode === "preset" ? "Preset active" : "Automatic"
                                    }
                                    Action {
                                        text: cameraInput.shotMode === "hold" ? "Resume tracking" : "Hold shot"
                                        enabled: studio.directorReady
                                        disabledReason: studio.liveVideoHint
                                        onClicked: cameraInput.shotMode === "hold" ? cameraInput.resumeTracking() : cameraInput.holdShot()
                                        hoverHint: cameraInput.shotMode === "hold" ? "Ctrl+R" : "Ctrl+H"
                                    }
                                }
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 6
                                    Repeater {
                                        model: studio.shotNames
                                        Action {
                                            required property int index
                                            required property string modelData
                                            text: modelData
                                            enabled: studio.directorReady
                                            disabledReason: studio.liveVideoHint
                                            onClicked: cameraInput.recallShot(index)
                                            hoverHint: "Ctrl+" + (index + 1)
                                        }
                                    }
                                    Action {
                                        text: "Save preset…"
                                        enabled: studio.directorReady
                                        disabledReason: studio.liveVideoHint
                                        onClicked: presetPopup.open()
                                    }
                                }
                                Action {
                                    text: "Resume tracking"
                                    visible: cameraInput.shotMode === "preset"
                                    onClicked: cameraInput.resumeTracking()
                                    hoverHint: "Ctrl+R"
                                }
                                Separator {}
                                SettingSwitch {
                                    id: globalHotkeys
                                    text: "Global shot shortcuts"
                                    checked: directorHotkeys.enabled
                                    onToggled: {
                                        directorHotkeys.enabled = checked
                                        checked = Qt.binding(() => directorHotkeys.enabled)
                                    }
                                    ToolTip.visible: hovered
                                    ToolTip.text: "Ctrl+Alt+1, 2, 3 for presets, H to hold, R to resume."
                                }
                                Detail {
                                    Layout.fillWidth: true
                                    text: directorHotkeys.status
                                    visible: text.length > 0
                                }
                                RowLayout {
                                    Layout.fillWidth: true
                                    FieldLabel { text: "Service profile"; color: studio.colors.muted }
                                    Select {
                                        id: profileMenu
                                        Layout.fillWidth: true
                                        model: cameraInput.profiles
                                        currentIndex: model.indexOf(cameraInput.profileName)
                                        displayText: currentIndex >= 0 ? currentText : "Choose a profile"
                                        Accessible.name: "Service profile"
                                        enabled: !monitor.publishing && model.length > 0
                                        onActivated: index => cameraInput.loadProfile(textAt(index))
                                    }
                                    Action {
                                        text: "Save profile…"
                                        onClicked: { profileField.text = cameraInput.profileName; profilePopup.open() }
                                    }
                                }
                                Detail { text: cameraInput.directorMessage; visible: text.length > 0 }
                            }
                        }
                    }

                    Panel {
                        Layout.row: workspace.wide ? 0 : 1
                        Layout.column: workspace.wide ? 1 : 0
                        Layout.rowSpan: workspace.wide ? 2 : 1
                        Layout.fillWidth: !workspace.wide
                        Layout.preferredWidth: workspace.wide ? 326 : -1
                        Layout.alignment: Qt.AlignTop
                        implicitHeight: controls.implicitHeight + 36
                        ColumnLayout {
                            id: controls
                            anchors.fill: parent
                            anchors.margins: 18
                            spacing: 9
                            RowLayout {
                                Layout.fillWidth: true
                                Heading { text: "Input"; Layout.fillWidth: true }
                                Action { text: "Video quality…"; onClicked: qualityPopup.open() }
                            }
                            FieldLabel { text: "Camera"; Layout.topMargin: 3; color: studio.colors.muted }
                            Select {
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
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 7
                                Action { text: "Refresh"; onClicked: cameraInput.refresh() }
                                Action {
                                    text: "Reconnect"
                                    enabled: !!cameraInput.preferred && !monitor.publishing
                                    disabledReason: monitor.publishing ? "Stop the test pattern to reconnect the camera."
                                                                       : "Choose a camera first."
                                    onClicked: cameraInput.reconnect()
                                }
                                Item { Layout.fillWidth: true }
                                Action {
                                    objectName: "stopCameraButton"
                                    text: "Stop"
                                    enabled: cameraInput.active
                                    disabledReason: "Choose a camera to start the feed."
                                    onClicked: cameraInput.stop()
                                }
                            }
                            FieldLabel { text: "Input format"; Layout.topMargin: 3; color: studio.colors.muted }
                            Select {
                                Layout.fillWidth: true
                                Accessible.name: "Input format"
                                model: [{id:"auto", name:"Automatic format"}].concat(cameraInput.modes)
                                textRole: "name"
                                valueRole: "id"
                                currentIndex: Math.max(0, model.findIndex(mode => mode.id === cameraInput.mode))
                                enabled: cameraInput.active
                                onActivated: cameraInput.selectMode(currentValue)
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

                            Separator { Layout.topMargin: 3; Layout.bottomMargin: 3 }
                            Heading { text: "Tracking" }
                            SettingSwitch {
                                text: "Auto track"
                                checked: cameraInput.tracking
                                onToggled: cameraInput.tracking = checked
                            }
                            SettingSwitch {
                                text: "Center subject"
                                checked: cameraInput.centerSubject
                                enabled: cameraInput.tracking
                                onToggled: cameraInput.centerSubject = checked
                            }
                            GridLayout {
                                Layout.fillWidth: true
                                columns: 2
                                columnSpacing: 9
                                rowSpacing: 6
                                FieldLabel { text: "Framing"; color: studio.colors.muted; Layout.fillWidth: true; Layout.preferredWidth: 1 }
                                FieldLabel { text: "Movement threshold"; color: studio.colors.muted; Layout.fillWidth: true; Layout.preferredWidth: 1 }
                                Select {
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 1
                                    Accessible.name: "Framing preset"
                                    model: [{label:"Wide", zoom:1.25}, {label:"Medium", zoom:1.65}, {label:"Close", zoom:2.0}]
                                    textRole: "label"
                                    valueRole: "zoom"
                                    currentIndex: Math.max(0, model.findIndex(preset => preset.zoom === cameraInput.maxZoom))
                                    enabled: cameraInput.tracking
                                    onActivated: cameraInput.maxZoom = currentValue
                                }
                                Select {
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 1
                                    Accessible.name: "Movement threshold"
                                    model: [{label:"Low", threshold:0.65}, {label:"Medium", threshold:1.0}, {label:"High", threshold:1.40}]
                                    textRole: "label"
                                    valueRole: "threshold"
                                    currentIndex: Math.max(0, model.findIndex(setting => setting.threshold === cameraInput.movementThreshold))
                                    enabled: cameraInput.tracking
                                    onActivated: cameraInput.movementThreshold = currentValue
                                    ToolTip.visible: hovered
                                    ToolTip.text: "Higher thresholds ignore more movement before reframing."
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                Layout.topMargin: 3
                                Detail {
                                    Layout.fillWidth: true
                                    text: cameraInput.editingZone ? "Drag around the part of the stage to track."
                                          : cameraInput.selectionPending ? "Locking selected person…" : cameraInput.pickerNotice || (cameraInput.picking ? "Click the person you want to follow."
                                          : cameraInput.active && cameraInput.trackingStatus.length
                                          ? cameraInput.trackingStatus : "Lock onto one person in a group.")
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                Action {
                                    text: cameraInput.picking ? "Cancel"
                                          : cameraInput.subjectLocked ? "Change subject" : "Select subject"
                                    primary: !cameraInput.picking
                                    enabled: studio.directorReady && cameraInput.tracking &&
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
                            RowLayout {
                                Layout.fillWidth: true
                                FieldLabel { text: "Stage zone"; color: studio.colors.muted; Layout.fillWidth: true }
                                Action {
                                    text: cameraInput.editingZone ? "Cancel" : "Edit zone"
                                    enabled: studio.directorReady && !cameraInput.picking
                                    disabledReason: cameraInput.picking ? "Close the subject picker to edit the stage zone."
                                                                       : studio.liveVideoHint
                                    onClicked: {
                                        cameraInput.editingZone = !cameraInput.editingZone
                                        if (cameraInput.editingZone) scroll.contentItem.contentY = 0
                                    }
                                }
                                Action {
                                    text: "Clear"
                                    enabled: cameraInput.stageZone.width < .999 || cameraInput.stageZone.height < .999
                                    disabledReason: "Draw a custom stage zone first."
                                    onClicked: cameraInput.clearStageZone()
                                }
                            }
                        }
                    }


                    Panel {
                        Layout.row: workspace.wide ? 1 : 2
                        Layout.column: 0
                        Layout.fillWidth: true
                        implicitHeight: outputDetails.implicitHeight + 32
                        GridLayout {
                            id: outputDetails
                            anchors.fill: parent
                            anchors.margins: 16
                            columns: width >= 620 ? 2 : 1
                            columnSpacing: 18
                            rowSpacing: 14
                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                Layout.alignment: Qt.AlignTop
                                spacing: 4
                                Heading { text: "Virtual camera" }
                                Detail {
                                    Layout.fillWidth: true
                                    text: monitor.registered
                                          ? "In your streaming app, select Cam Subject Tracker Camera as the video source."
                                          : "Install the x64 MSI to register Cam Subject Tracker Camera."
                                }
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                Layout.alignment: Qt.AlignTop
                                spacing: 4
                                Heading { text: "Camera audio" }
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

                    RowLayout {
                        Layout.row: workspace.wide ? 2 : 3
                        Layout.column: 0
                        Layout.columnSpan: workspace.columns
                        Layout.fillWidth: true
                        spacing: 12
                        Detail {
                            Layout.fillWidth: true
                            wrapMode: Text.NoWrap
                            elide: Text.ElideRight
                            text: systemName + "  ·  " + graphicsName
                            font.pixelSize: 11
                        }
                        AbstractButton {
                            id: developerCredit
                            text: "Developed by Rommel Cuneta"
                            hoverEnabled: true
                            focusPolicy: Qt.TabFocus
                            implicitWidth: contentItem.implicitWidth + 8
                            implicitHeight: 25
                            Accessible.description: "Opens rommelcuneta.com"
                            onClicked: Qt.openUrlExternally("https://rommelcuneta.com/")
                            ButtonCursor {}
                            contentItem: Detail {
                                text: developerCredit.text
                                color: studio.colors.accent
                                font.pixelSize: 12
                                font.underline: developerCredit.hovered || developerCredit.visualFocus
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                color: developerCredit.visualFocus ? studio.colors.hover : "transparent"
                                border.color: developerCredit.visualFocus ? studio.colors.accent : "transparent"
                                radius: 5
                            }
                            ToolTip.visible: hovered
                            ToolTip.text: "rommelcuneta.com"
                        }
                        Action {
                            text: "Updates…"
                            Accessible.name: "Check for app updates"
                            onClicked: {
                                updatePopup.open()
                                if (!studio.updateAvailable) updates.check()
                            }
                        }
                        Action {
                            text: "Donate…"
                            onClicked: donatePopup.open()
                        }
                        Detail { text: "v" + appVersion; font.pixelSize: 11 }
                    }
                }
            }
        }
    }
}
