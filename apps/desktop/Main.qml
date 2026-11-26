import QtQuick
import QtQuick.Window
import QtQuick.Layouts
import QtQuick.Controls.Basic
import CamTracker 1.0

Window {
    id: window
    width: 960; height: 780
    minimumWidth: 640; minimumHeight: 560
    visible: true
    color: "#151b1d"
    title: "Cam Subject Tracker"
    component Caption: Text { color: "#a4b4b4"; font.pixelSize: 13; font.family: "Segoe UI" }
    component Value: Text { color: "#eef2ed"; font.pixelSize: 16; font.family: "Segoe UI" }
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 28
        spacing: 15
        RowLayout {
            Layout.fillWidth: true
            Text { text: "Cam Subject Tracker"; font.family: "Segoe UI"; font.weight: Font.DemiBold; font.pixelSize: 26; color: "#edf2ec" }
            Item { Layout.fillWidth: true }
            Caption { text: "v" + appVersion }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: "#354142" }
        RowLayout {
            Layout.fillWidth: true
            ComboBox {
                id: deviceBox
                Layout.fillWidth: true
                model: cameraInput.devices
                textRole: "name"; valueRole: "link"
                displayText: { const i = model.findIndex(d => d.link === cameraInput.preferred); return i >= 0 ? model[i].name : "Select an input camera" }
                enabled: !monitor.publishing
                onActivated: cameraInput.selectCamera(currentValue)
            }
            Button { text: "Refresh"; onClicked: cameraInput.refresh() }
            Button { text: "Reconnect"; enabled: !!cameraInput.preferred && !monitor.publishing; onClicked: cameraInput.reconnect() }
            Button { text: "Stop"; enabled: cameraInput.active; onClicked: cameraInput.stop() }
        }
        RowLayout {
            Caption { text: cameraInput.status; Layout.fillWidth: true; wrapMode: Text.WordWrap }
            ComboBox {
                Layout.preferredWidth: 210
                model: [{id:"auto",name:"Automatic format"}].concat(cameraInput.modes)
                textRole: "name"; valueRole: "id"
                currentIndex: Math.max(0, model.findIndex(m => m.id === cameraInput.mode))
                enabled: cameraInput.active
                onActivated: cameraInput.selectMode(currentValue)
            }
            CheckBox { text: "Auto reconnect"; checked: cameraInput.automatic; onToggled: cameraInput.automatic=checked }
        }
        RowLayout {
            Layout.fillWidth: true
            Value { text: "Output monitor" }
            Item { Layout.fillWidth: true }
            Rectangle { width: 8; height: 8; radius: 4; color: monitor.live ? "#80d6aa" : "#e1bc75" }
            Caption { text: monitor.live ? (cameraInput.active ? "Camera feed" : "Test pattern") : "Standby" }
        }
        Rectangle {
            color: "#0d1214"; Layout.fillWidth: true; Layout.fillHeight: true
            OutputMonitor {
                id: monitor
                objectName: "monitor"
                anchors.centerIn: parent
                width: Math.min(parent.width, parent.height * 16/9); height: width * 9/16
            }
        }
        RowLayout {
            Layout.fillWidth: true; spacing: 16
            ColumnLayout {
                Layout.fillWidth: true; spacing: 3
                Value { text: "Cam Subject Tracker Camera" }
                Caption { text: (monitor.registered ? "Registered" : "Registration missing") + "   ·   1920 × 1080   ·   30 fps" }
            }
            Button {
                id: control
                objectName: "patternButton"
                onClicked: monitor.togglePattern()
                enabled: !cameraInput.active && (monitor.publishing || !monitor.live)
                text: monitor.publishing ? "Stop test pattern" : "Start test pattern"
                Accessible.name: text
                padding: 12
                contentItem: Text { text: control.text; color: "#0e3024"; horizontalAlignment: Text.AlignHCenter; font.weight: Font.DemiBold }
                background: Rectangle { radius: 5; color: control.down ? "#78bb98" : "#a5debb"; border.width: control.activeFocus ? 2 : 0; border.color: "#ffffff" }
            }
        }
        Caption {
            Layout.fillWidth: true; wrapMode: Text.WordWrap
            text: monitor.message || (monitor.registered ? "In OBS, add a Video Capture Device and select Cam Subject Tracker Camera." : "Install the x64 MSI to make this output available in OBS.")
            color: monitor.message ? "#ffc095" : "#b9c7c5"
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: "#354142" }
        Caption { Layout.fillWidth: true; elide: Text.ElideRight; text: systemName + "   /   " + graphicsName }
    }
}
