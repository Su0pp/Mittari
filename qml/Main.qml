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

    // Every page in StackLayout order; `key` is used by settings and command-line flags
    readonly property var pageInfo: [
        { key: "overview", icon: Icons.overview, label: qsTr("Overview") },
        { key: "processes", icon: Icons.processes, label: qsTr("Processes") },
        { key: "cpu", icon: Icons.cpu, label: qsTr("Processor") },
        { key: "memory", icon: Icons.memory, label: qsTr("Memory") },
        { key: "disks", icon: Icons.disk, label: qsTr("Disks") },
        { key: "network", icon: Icons.network, label: qsTr("Network") },
        { key: "gpu", icon: Icons.gpu, label: qsTr("Graphics") },
        { key: "sensors", icon: Icons.thermometer, label: qsTr("Sensors") },
        { key: "power", icon: Icons.battery, label: qsTr("Power") },
        { key: "settings", icon: Icons.cog, label: qsTr("Settings") }
    ]
    readonly property int settingsPage: 9
    readonly property int powerPage: 8
    function pageIndex(key) {
        for (let i = 0; i < pageInfo.length; ++i) if (pageInfo[i].key === key) return i
        return -1
    }
    function shown(i) {
        if (i === 0 || i === settingsPage) return true
        if (i === powerPage && !SystemMonitor.hasPowerInfo) return false // nothing to show on this machine
        return !Settings.hiddenPages.includes(pageInfo[i].key)
    }
    // Ctrl+number and Ctrl+Tab go through the pages that are showing
    function go(i) { if (i >= 0 && i < pageInfo.length && shown(i)) pages.currentIndex = i }
    function step(d) {
        let i = pages.currentIndex
        for (let n = 0; n < pageInfo.length; ++n) {
            i = (i + d + pageInfo.length) % pageInfo.length
            if (shown(i)) { pages.currentIndex = i; return }
        }
    }
    readonly property var railItems: pageInfo.map((p, i) => ({ icon: p.icon, label: p.label, page: i, bottom: i === settingsPage }))
                                             .filter(p => shown(p.page))
    readonly property bool detailPage: pages.currentIndex >= 2 && pages.currentIndex !== settingsPage

    // Colours: Tokyo Night or from the wallpaper on this window's screen (same engine as Kansio/Kuva)
    Binding { target: Theme; property: "pal"; value: ColorScheme.colors }
    Binding { target: ColorScheme; property: "mode"; value: Settings.colorMode }
    Binding { target: ColorScheme; property: "screenName"; value: win.screen ? win.screen.name : "" }
    Component.onCompleted: ColorScheme.refresh()
    // Hiding the page that's showing goes back to the overview
    Connections {
        target: Settings
        function onChanged() { if (!win.shown(pages.currentIndex)) pages.currentIndex = 0 }
    }
    Connections {
        target: SystemMonitor
        function onNamesChanged() { if (!win.shown(pages.currentIndex)) pages.currentIndex = 0 }
    }

    // The process list only reads /proc while it's on screen.
    Binding { target: ProcessModel; property: "active"; value: pages.currentIndex === 1 && win.visibility !== Window.Minimized }
    // Which programs use the GPU is only worked out while its page is showing.
    Binding { target: SystemMonitor; property: "gpuDetail"; value: pages.currentIndex === 6 && win.visibility !== Window.Minimized }
    Binding { target: SystemMonitor; property: "netDetail"; value: pages.currentIndex === 5 && win.visibility !== Window.Minimized }
    Connections {
        target: SystemMonitor
        function onSampled() { if (ProcessModel.active) ProcessModel.refresh() }
    }

    Shortcut { sequence: "Ctrl+1"; onActivated: win.go(0) }
    Shortcut { sequence: "Ctrl+2"; onActivated: win.go(1) }
    Shortcut { sequence: "Ctrl+3"; onActivated: win.go(2) }
    Shortcut { sequence: "Ctrl+4"; onActivated: win.go(3) }
    Shortcut { sequence: "Ctrl+5"; onActivated: win.go(4) }
    Shortcut { sequence: "Ctrl+6"; onActivated: win.go(5) }
    Shortcut { sequence: "Ctrl+7"; onActivated: win.go(6) }
    Shortcut { sequence: "Ctrl+8"; onActivated: win.go(7) }
    Shortcut { sequence: "Ctrl+9"; onActivated: win.go(win.powerPage) }
    Shortcut { sequence: "Ctrl+0"; onActivated: win.go(win.settingsPage) }
    Shortcut { sequence: "Ctrl+,"; onActivated: win.go(win.settingsPage) }
    Shortcut { sequence: "Ctrl+Tab"; onActivated: win.step(1) }
    Shortcut { sequence: "Ctrl+Shift+Tab"; onActivated: win.step(-1) }
    Shortcut { sequence: "Ctrl+F"; onActivated: { pages.currentIndex = 1; processes.focusSearch() } }
    Shortcut { sequence: "Ctrl+P"; onActivated: SystemMonitor.paused = !SystemMonitor.paused }
    Shortcut { sequences: [StandardKey.Quit, "Ctrl+W"]; onActivated: Qt.quit() }

    NavRail {
        id: rail
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
        items: win.railItems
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
                // A --page flag wins, then the start page from Settings ("last" = where you left off)
                for (let i = 0; i < win.pageInfo.length; ++i)
                    if (Qt.application.arguments.indexOf("--" + win.pageInfo[i].key) >= 0) return i
                const key = Settings.startPage === "last" ? Settings.lastPage : Settings.startPage
                const i = win.pageIndex(key)
                return i >= 0 && win.shown(i) ? i : 0
            }
            onCurrentIndexChanged: Settings.lastPage = win.pageInfo[currentIndex].key

            OverviewPage { }
            ProcessesPage {
                id: processes
                onMessage: t => snackbar.show(t)
            }
            CpuPage { }
            MemoryPage { }
            DisksPage { }
            NetworkPage {
                onOpenProcess: pid => {
                    pages.currentIndex = 1
                    processes.reveal(pid)
                }
            }
            GpuPage {
                onOpenProcess: pid => {
                    pages.currentIndex = 1
                    processes.reveal(pid)
                }
            }
            SensorsPage { }
            PowerPage { onMessage: t => snackbar.show(t) }
            SettingsPage { pages: win.pageInfo.filter(p => p.key !== "settings") }
        }
    }

    Snackbar { id: snackbar }
}
