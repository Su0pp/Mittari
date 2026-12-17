import QtQuick
import QtQuick.Window
import QtQuick.Layouts
import Mittari

Window {
    id: win
    width: 1320
    height: 900
    minimumWidth: 960
    minimumHeight: 600
    visible: true
    title: "Mittari"
    color: Theme.bg

    readonly property var pageInfo: [
        { icon: Icons.overview, label: qsTr("Overview") },
        { icon: Icons.processes, label: qsTr("Processes") }
    ]

    // The process list only reads /proc while it's on screen.
    Binding { target: ProcessModel; property: "active"; value: pages.currentIndex === 1 && win.visibility !== Window.Minimized }
    Connections {
        target: SystemMonitor
        function onSampled() { if (ProcessModel.active) ProcessModel.refresh() }
    }

    Shortcut { sequence: "Ctrl+1"; onActivated: pages.currentIndex = 0 }
    Shortcut { sequence: "Ctrl+2"; onActivated: pages.currentIndex = 1 }
    Shortcut { sequence: "Ctrl+F"; onActivated: { pages.currentIndex = 1; processes.focusSearch() } }
    Shortcut { sequence: "Ctrl+P"; onActivated: SystemMonitor.paused = !SystemMonitor.paused }
    Shortcut { sequences: [StandardKey.Quit, "Ctrl+W"]; onActivated: Qt.quit() }

    NavRail {
        id: rail
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
        items: win.pageInfo
        current: pages.currentIndex
        onPicked: i => pages.currentIndex = i
    }

    Item {
        id: content
        anchors { left: rail.right; right: parent.right; top: parent.top; bottom: parent.bottom }

        // ---- Header ----
        Item {
            id: header
            anchors { top: parent.top; left: parent.left; right: parent.right; topMargin: Theme.edge; rightMargin: Theme.edge }
            height: 56

            Column {
                anchors { left: parent.left; verticalCenter: parent.verticalCenter; right: controls.left; rightMargin: 16 }
                spacing: 2
                Text {
                    text: win.pageInfo[pages.currentIndex].label
                    color: Theme.text
                    font { family: Theme.font; pixelSize: Theme.textHeadline; weight: Font.Medium }
                }
                Text {
                    width: parent.width
                    text: [SystemMonitor.hostName, SystemMonitor.osName, "Linux " + SystemMonitor.kernel].filter(s => s).join("  ·  ")
                    color: Theme.textMuted
                    elide: Text.ElideRight
                    font { family: Theme.font; pixelSize: Theme.textSmall }
                }
            }

            Row {
                id: controls
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                spacing: 10

                StatChip {
                    anchors.verticalCenter: parent.verticalCenter
                    height: 40
                    icon: Icons.timer
                    label: qsTr("Up")
                    value: SystemMonitor.formatDuration(SystemMonitor.uptime)
                }
                Segmented {
                    anchors.verticalCenter: parent.verticalCenter
                    options: [
                        { label: "0.5 s", value: 500 },
                        { label: "1 s", value: 1000 },
                        { label: "2 s", value: 2000 },
                        { label: "5 s", value: 5000 }
                    ]
                    current: SystemMonitor.interval
                    onPicked: v => SystemMonitor.interval = v
                }
                IconButton {
                    anchors.verticalCenter: parent.verticalCenter
                    icon: SystemMonitor.paused ? Icons.play : Icons.pause
                    checked: SystemMonitor.paused
                    tip: SystemMonitor.paused ? qsTr("Resume (Ctrl+P)") : qsTr("Pause (Ctrl+P)")
                    onClicked: SystemMonitor.paused = !SystemMonitor.paused
                }
            }
        }

        StackLayout {
            id: pages
            anchors { top: header.bottom; topMargin: Theme.edge; left: parent.left; right: parent.right; bottom: parent.bottom }
            currentIndex: Qt.application.arguments.indexOf("--processes") >= 0 ? 1 : 0

            OverviewPage { }
            ProcessesPage {
                id: processes
                onMessage: t => snackbar.show(t)
            }
        }
    }

    Snackbar { id: snackbar }
}
