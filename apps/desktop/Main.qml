import QtQuick
import QtQuick.Window

Window {
    width: 720
    height: 440
    visible: true
    color: "#182023"
    title: "Cam Subject Tracker"
    Column {
        anchors.centerIn: parent
        spacing: 14
        Text { text: "Cam Subject Tracker"; color: "#f2f4ee"; font.pixelSize: 32 }
        Text { text: "Version " + appVersion; color: "#92cda6" }
        Text { text: systemName + "  /  " + graphicsName; color: "#c4cecc" }
    }
}
