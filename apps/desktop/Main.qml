import QtQuick
import QtQuick.Window
import QtQuick.Layouts
import QtQuick.Controls.Basic
import CamTracker 1.0

Window {
    id: studio
    width: 1230
    height: 820
    minimumWidth: 520
    minimumHeight: 560
    visible: true
    color: canvas
    title: "Cam Subject Tracker"

    readonly property color canvas: "#0b111d"
    readonly property color surface: "#111b2b"
    readonly property color field: "#0c1523"
    readonly property color line: "#263449"
    readonly property color ink: "#eef4ff"
    readonly property color muted: "#a4b3c9"
    readonly property color mint: "#58e1ae"
    readonly property color amber: "#f7cc89"
    readonly property url appIcon: "qrc:/assets/app-icon.png"

    component Copy: Text {
        color: studio.ink
        font.family: uiFont
        font.pixelSize: 14
    }

    component Detail: Copy {
        color: studio.muted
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
        color: studio.line
    }

    component Panel: Rectangle {
        radius: 12
        border.color: studio.line
        color: studio.surface
    }

    component StatusPill: Rectangle {
        id: pill
        property string label
        property color tone: studio.mint
        property color tint: "#142d2b"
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

    component Action: Button {
        id: button
        property bool primary: false
        hoverEnabled: true
        font.family: uiFont
        font.pixelSize: 13
        font.weight: Font.DemiBold
        implicitHeight: 36
        leftPadding: 13
        rightPadding: 13
        contentItem: Text {
            text: button.text
            font: button.font
            color: !button.enabled ? studio.muted : button.primary ? "#0c2a24" : studio.ink
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        background: Rectangle {
            radius: 7
            color: !button.enabled ? studio.field : button.primary
                   ? (button.down ? "#38bd90" : button.hovered ? "#7aecbf" : studio.mint)
                   : (button.down ? "#192b42" : button.hovered ? "#1d2a3d" : studio.surface)
            border.color: button.visualFocus ? studio.mint
                          : button.primary && button.enabled ? color : studio.line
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
        indicator: Canvas {
            x: select.width - width - 12
            y: (select.height - height) / 2
            width: 10
            height: 6
            onPaint: {
                const ctx = getContext("2d")
                ctx.clearRect(0, 0, width, height)
                ctx.strokeStyle = studio.muted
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
            color: select.enabled && select.currentIndex >= 0 ? studio.ink : studio.muted
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        background: Rectangle {
            radius: 7
            color: studio.field
            border.color: select.visualFocus || select.popup.visible ? studio.mint
                          : select.hovered && select.enabled ? "#516781" : studio.line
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
            contentItem: Text {
                text: option.text
                font: select.font
                color: option.index === select.currentIndex ? studio.mint : studio.ink
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
            background: Rectangle {
                radius: 5
                color: option.highlighted || option.hovered ? "#213047" : "transparent"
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
            background: Rectangle { color: "#152136"; radius: 8; border.color: studio.line }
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
        contentItem: Text {
            text: setting.text
            font: setting.font
            color: setting.enabled ? studio.ink : studio.muted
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
            color: setting.checked && setting.enabled ? studio.mint : "#35465e"
            border.color: setting.visualFocus ? studio.ink : "transparent"
            Rectangle {
                x: setting.checked ? parent.width - width - 3 : 3
                y: 3
                width: 14
                height: 14
                radius: 7
                color: setting.checked && setting.enabled ? "#11332b" : "#eff5ff"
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

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 66
            color: "#0e1726"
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
                Heading { text: "Cam Subject Tracker"; font.pixelSize: 18; Layout.fillWidth: true }
                StatusPill {
                    label: monitor.registered ? "OBS camera ready" : "OBS registration missing"
                    tone: monitor.registered ? studio.mint : studio.amber
                    tint: monitor.registered ? "#132c2a" : "#35291f"
                }
            }
        }
        Separator {}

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
                                    Heading { text: cameraInput.picking ? "Select subject" : "Output preview"; Layout.fillWidth: true }
                                    StatusPill {
                                        label: cameraInput.picking ? "Full-frame preview"
                                               : monitor.live ? (cameraInput.active ? "Live" : "Test pattern") : "Standby"
                                        tone: monitor.live ? studio.mint : studio.muted
                                        tint: monitor.live ? "#132c2a" : "#1d2b40"
                                    }
                                }
                                Rectangle {
                                    id: stage
                                    Layout.fillWidth: true
                                    implicitHeight: width * 9/16
                                    color: "#09111e"
                                    radius: 8
                                    border.color: studio.line
                                    clip: true

                                    OutputMonitor {
                                        id: monitor
                                        objectName: "monitor"
                                        anchors.fill: parent
                                        anchors.margins: 1
                                        opacity: live && !cameraInput.picking ? 1 : 0
                                    }
                                    OutputMonitor {
                                        id: selectionMonitor
                                        selectionPreview: true
                                        anchors.fill: monitor
                                        visible: cameraInput.picking
                                        opacity: live ? 1 : 0
                                    }
                                    Item {
                                        anchors.fill: monitor
                                        Repeater {
                                            model: (cameraInput.picking ? selectionMonitor.live : monitor.live) &&
                                                   cameraInput.active && cameraInput.tracking ? cameraInput.boxes : []
                                            AbstractButton {
                                                id: candidate
                                                required property var modelData
                                                Accessible.name: "Lock person " + (modelData.personIndex + 1)
                                                x: modelData.x * monitor.width
                                                y: modelData.y * monitor.height
                                                width: modelData.w * monitor.width
                                                height: modelData.h * monitor.height
                                                hoverEnabled: true
                                                onClicked: cameraInput.lockPerson(modelData.personFrame, modelData.personIndex)
                                                background: Rectangle {
                                                    color: candidate.hovered || candidate.visualFocus ? "#3258e1ae" : "transparent"
                                                    border.width: candidate.modelData.current || candidate.hovered || candidate.visualFocus ? 3 : 2
                                                    border.color: candidate.modelData.current ? studio.mint : studio.amber
                                                    radius: 5
                                                }
                                                Copy {
                                                    visible: cameraInput.picking && candidate.width > 27 && candidate.height > 22
                                                    text: candidate.modelData.personIndex + 1
                                                    color: studio.amber
                                                    x: 5
                                                    y: 3
                                                    font.weight: Font.DemiBold
                                                    style: Text.Outline
                                                    styleColor: studio.canvas
                                                }
                                            }
                                        }
                                    }

                                    ColumnLayout {
                                        anchors.centerIn: parent
                                        width: Math.min(parent.width - 32, 310)
                                        visible: cameraInput.picking ? !selectionMonitor.live : !monitor.live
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
                                            text: cameraInput.picking ? "Opening full-frame preview"
                                                  : cameraInput.active ? "Waiting for camera" : "No video input"
                                        }
                                        Detail {
                                            Layout.fillWidth: true
                                            horizontalAlignment: Text.AlignHCenter
                                            text: cameraInput.picking ? "" : cameraInput.active ? cameraInput.status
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
                                        text: monitor.publishing ? "Stop test pattern" : "Start test pattern"
                                        onClicked: monitor.togglePattern()
                                    }
                                }
                                Detail {
                                    Layout.fillWidth: true
                                    color: studio.amber
                                    text: monitor.message
                                    visible: text.length > 0
                                }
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
                            Heading { text: "Input" }
                            FieldLabel { text: "Camera"; Layout.topMargin: 3; color: studio.muted }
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
                                    onClicked: cameraInput.reconnect()
                                }
                                Item { Layout.fillWidth: true }
                                Action { text: "Stop"; enabled: cameraInput.active; onClicked: cameraInput.stop() }
                            }
                            FieldLabel { text: "Input format"; Layout.topMargin: 3; color: studio.muted }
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
                                FieldLabel { text: "Framing"; color: studio.muted; Layout.fillWidth: true; Layout.preferredWidth: 1 }
                                FieldLabel { text: "Movement threshold"; color: studio.muted; Layout.fillWidth: true; Layout.preferredWidth: 1 }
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
                                    text: cameraInput.pickerNotice || (cameraInput.picking ? "Click the person you want to follow."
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
                                    enabled: monitor.live && cameraInput.active && cameraInput.tracking
                                    onClicked: cameraInput.picking = !cameraInput.picking
                                }
                                Action {
                                    text: "Unlock subject"
                                    visible: cameraInput.subjectLocked && !cameraInput.picking
                                    onClicked: cameraInput.resetSubject()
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
                                Heading { text: "OBS video" }
                                Detail {
                                    Layout.fillWidth: true
                                    text: monitor.registered
                                          ? "Video Capture Device → Cam Subject Tracker Camera"
                                          : "Install the x64 MSI to register Cam Subject Tracker Camera."
                                }
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                Layout.alignment: Qt.AlignTop
                                spacing: 4
                                Heading { text: "OBS audio" }
                                Detail {
                                    Layout.fillWidth: true
                                    text: cameraInput.audioInputs.length
                                          ? "Audio Input Capture → " + cameraInput.audioInputs.join(" or ")
                                          : "Add Audio Input Capture and select your camera microphone or capture card."
                                }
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
                        Detail { text: "v" + appVersion; font.pixelSize: 11 }
                    }
                }
            }
        }
    }
}
