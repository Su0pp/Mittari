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
        { icon: Icons.processes, label: qsTr("Processes") },
        { icon: Icons.cpu, label: qsTr("Processor") },
        { icon: Icons.memory, label: qsTr("Memory") },
        { icon: Icons.disk, label: qsTr("Disks") },
        { icon: Icons.network, label: qsTr("Network") },
        { icon: Icons.gpu, label: qsTr("Graphics") },
        { icon: Icons.thermometer, label: qsTr("Sensors") }
    ]
    readonly property bool detailPage: pages.currentIndex >= 2

    // The process list only reads /proc while it's on screen.
    Binding { target: ProcessModel; property: "active"; value: pages.currentIndex === 1 && win.visibility !== Window.Minimized }
    // Which programs use the GPU is only worked out while its page is showing.
    Binding { target: SystemMonitor; property: "gpuDetail"; value: pages.currentIndex === 6 && win.visibility !== Window.Minimized }
    Connections {
        target: SystemMonitor
        function onSampled() { if (ProcessModel.active) ProcessModel.refresh() }
    }

    Shortcut { sequence: "Ctrl+1"; onActivated: pages.currentIndex = 0 }
    Shortcut { sequence: "Ctrl+2"; onActivated: pages.currentIndex = 1 }
    Shortcut { sequence: "Ctrl+3"; onActivated: pages.currentIndex = 2 }
    Shortcut { sequence: "Ctrl+4"; onActivated: pages.currentIndex = 3 }
    Shortcut { sequence: "Ctrl+5"; onActivated: pages.currentIndex = 4 }
    Shortcut { sequence: "Ctrl+6"; onActivated: pages.currentIndex = 5 }
    Shortcut { sequence: "Ctrl+7"; onActivated: pages.currentIndex = 6 }
    Shortcut { sequence: "Ctrl+8"; onActivated: pages.currentIndex = 7 }
    Shortcut { sequence: "Ctrl+Tab"; onActivated: pages.currentIndex = (pages.currentIndex + 1) % win.pageInfo.length }
    Shortcut { sequence: "Ctrl+Shift+Tab"; onActivated: pages.currentIndex = (pages.currentIndex + win.pageInfo.length - 1) % win.pageInfo.length }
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

                Segmented {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: win.detailPage
                    options: [
                        { label: "2 min", value: 120 },
                        { label: "10 min", value: 600 },
                        { label: "30 min", value: 1800 },
                        { label: "1 h", value: 3600 }
                    ]
                    current: SystemMonitor.range
                    onPicked: v => SystemMonitor.range = v
                }
                StatChip {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: !win.detailPage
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
            currentIndex: {
                const pages = ["--overview", "--processes", "--cpu", "--memory", "--disks", "--network", "--gpu", "--sensors"]
                for (let i = 0; i < pages.length; ++i)
                    if (Qt.application.arguments.indexOf(pages[i]) >= 0) return i
                return 0
            }

            OverviewPage { }
            ProcessesPage {
                id: processes
                onMessage: t => snackbar.show(t)
            }
            CpuPage { }
            MemoryPage { }
            DisksPage { }
            NetworkPage { }
            GpuPage {
                onOpenProcess: pid => {
                    pages.currentIndex = 1
                    processes.reveal(pid)
                }
            }
            SensorsPage { }
        }
    }

    Snackbar { id: snackbar }
}
