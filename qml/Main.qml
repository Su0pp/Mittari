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
    // `mittari --pick` stays out of the way until a window has been clicked
    property bool ready: !Qt.application.arguments.includes("--pick")
    visible: ready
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
        { key: "services", icon: Icons.services, label: qsTr("Services") },
        { key: "startup", icon: Icons.rocket, label: qsTr("Startup") },
        { key: "settings", icon: Icons.cog, label: qsTr("Settings") }
    ]
    readonly property int settingsPage: 11
    readonly property int startupPage: 10
    readonly property int servicesPage: 9
    readonly property int powerPage: 8
    function pageIndex(key) {
        for (let i = 0; i < pageInfo.length; ++i) if (pageInfo[i].key === key) return i
        return -1
    }
    function shown(i) {
        if (i === 0 || i === settingsPage) return true
        if (i === powerPage && !SystemMonitor.hasPowerInfo) return false // nothing to show on this machine
        if (i === servicesPage && !Services.available) return false
        if (i === visiting) return true
        return !Settings.hiddenPages.includes(pageInfo[i].key)
    }
    // A page that's hidden in Settings but opened anyway, by search or a link from another
    // page. It's in the rail until you leave it.
    property int visiting: -1
    function visit(i) {
        if (!shown(i)) visiting = i
        pages.currentIndex = i
    }
    function openProcess(pid) {
        visit(1)
        processes.item.reveal(pid)
    }
    function openApp(name) {
        visit(1)
        processes.item.revealApp(name)
    }
    // What an alert is about: a page's key and something on it
    function openAlert(key, detail) {
        ready = true
        if (key === "processes" && detail !== "") openApp(detail)
        else if (key === "services" && detail !== "") {
            visit(servicesPage)
            services.item.reveal(detail.slice(0, detail.indexOf(":")), detail.slice(detail.indexOf(":") + 1))
        } else if (pageIndex(key) >= 0) openCard(key, detail)
    }
    Connections {
        target: SystemMonitor.alerts
        function onOpenRequested(page, detail) {
            win.openAlert(page, detail)
            if (win.visibility === Window.Minimized) win.showNormal()
            win.raise()
            win.requestActivate()
        }
        function onTestFailed(error) { snackbar.show(qsTr("Nothing here shows notifications. %1").arg(error)) }
    }
    // Opens a page and scrolls to one of its cards
    function openCard(key, card) {
        visit(pageIndex(key))
        if (card !== "") { revealSoon.card = card; revealSoon.restart() }
    }
    Timer {
        id: showSoon
        interval: 400
        onTriggered: win.openAlert(win.pageInfo[pages.currentIndex].key, Qt.application.arguments.find(a => a.startsWith("--show=")).slice(7))
    }
    // Gives the memory of a page that was taken down back to the system
    Timer {
        id: tidyUp
        interval: 500
        onTriggered: { gc(); SystemMonitor.releaseMemory() }
    }
    // A page that hasn't been shown yet needs a moment to lay itself out
    Timer {
        id: revealSoon
        property string card
        interval: 80
        onTriggered: win.revealCard(pages.children[pages.currentIndex].item, card)
    }
    function findCard(item, key) {
        if (item.cardKey === key) return item
        for (let i = 0; i < item.children.length; ++i) {
            const hit = findCard(item.children[i], key)
            if (hit) return hit
        }
        return null
    }
    function revealCard(page, key) {
        const card = findCard(page.contentItem, key)
        if (!card) return
        const y = card.mapToItem(page.contentItem, 0, 0).y
        page.contentY = Math.max(0, Math.min(page.contentHeight - page.height, y - 8))
        card.flash()
    }
    function pickWindow() {
        if (Windows.compositor !== "") snackbar.show(qsTr("Click the window you want to look up. Esc cancels."))
        Windows.pick()
    }
    Connections {
        target: Windows
        function onPicked(pid, title) {
            win.ready = true
            win.openProcess(pid)
            snackbar.show(qsTr("“%1” is process %2").arg(title).arg(pid))
        }
        function onCancelled() {
            if (!win.ready) Qt.quit()
            else snackbar.shown = false
        }
        function onFailed(message) { win.ready = true; snackbar.show(message) }
        function onNeedList() { win.ready = true; snackbar.shown = false; palette.show(true) }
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
    readonly property bool detailPage: pages.currentIndex >= 2 && pages.currentIndex < servicesPage

    // Colours: Tokyo Night or from the wallpaper on this window's screen (same engine as Kansio/Kuva)
    Binding { target: Theme; property: "pal"; value: ColorScheme.colors }
    Binding { target: ColorScheme; property: "mode"; value: Settings.colorMode }
    Binding { target: ColorScheme; property: "screenName"; value: win.screen ? win.screen.name : "" }
    Component.onCompleted: {
        ColorScheme.refresh()
        if (!ready) Windows.pick()
        // --show=something: with a page's flag, what to go to on it (a clicked notification)
        const show = Qt.application.arguments.find(a => a.startsWith("--show="))
        if (show) showSoon.start()
    }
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
    Binding { target: Services; property: "active"; value: pages.currentIndex === win.servicesPage && win.visibility !== Window.Minimized }
    Binding { target: Startup; property: "active"; value: pages.currentIndex === win.startupPage && win.visibility !== Window.Minimized }
    Connections {
        target: SystemMonitor
        function onSampled() { if (ProcessModel.active) ProcessModel.refresh() }
        function onIntervalChanged() { ProcessModel.respace(SystemMonitor.interval) }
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
    Shortcut { sequence: "Ctrl+F"; onActivated: {
        if (pages.currentIndex === win.servicesPage) { services.item.focusSearch(); return }
        win.visit(1)
        processes.item.focusSearch()
    } }
    Shortcut { sequence: "Ctrl+K"; onActivated: palette.show() }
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
                        { label: "1 h", value: 3600 },
                        { label: "24 h", value: 86400 },
                        { label: "7 d", value: 604800 }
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
                    // Also in Settings, for windows too narrow for both
                    visible: !win.detailPage || win.width >= 1200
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
                    icon: Icons.search
                    tip: qsTr("Search everything (Ctrl+K)")
                    onClicked: palette.show()
                }
                IconButton {
                    id: bell
                    anchors.verticalCenter: parent.verticalCenter
                    visible: SystemMonitor.alerts.options.enabled || SystemMonitor.alerts.log.length > 0
                    icon: Icons.bell
                    tip: alerts.opened ? "" : SystemMonitor.alerts.unread > 0 ? qsTr("New alerts") : qsTr("Alerts")
                    onClicked: alerts.openUnder(bell)
                    Rectangle {
                        visible: SystemMonitor.alerts.unread > 0
                        anchors { right: parent.right; top: parent.top; margins: 1 }
                        width: Math.max(16, count.implicitWidth + 8); height: 16; radius: 8
                        color: Theme.red
                        Text {
                            id: count
                            anchors.centerIn: parent
                            text: SystemMonitor.alerts.unread
                            color: Theme.bg
                            font { family: Theme.font; pixelSize: 10; weight: Font.Bold }
                        }
                    }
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
            onCurrentIndexChanged: {
                if (currentIndex !== win.visiting) win.visiting = -1
                Settings.lastPage = win.pageInfo[currentIndex].key
            }

            component Page: PageLoader { onUnloaded: tidyUp.restart() }

            Page { sourceComponent: Component { OverviewPage { } } }
            Page {
                id: processes
                sourceComponent: Component {
                    ProcessesPage {
                        onMessage: t => snackbar.show(t)
                        onPickWindow: win.pickWindow()
                    }
                }
            }
            Page { sourceComponent: Component { CpuPage { } } }
            Page { sourceComponent: Component { MemoryPage { } } }
            Page { sourceComponent: Component { DisksPage { } } }
            Page { sourceComponent: Component { NetworkPage { onOpenProcess: pid => win.openProcess(pid) } } }
            Page { sourceComponent: Component { GpuPage { onOpenProcess: pid => win.openProcess(pid) } } }
            Page { sourceComponent: Component { SensorsPage { } } }
            Page { sourceComponent: Component { PowerPage { onMessage: t => snackbar.show(t) } } }
            Page {
                id: services
                sourceComponent: Component {
                    ServicesPage {
                        onMessage: t => snackbar.show(t)
                        onOpenProcess: pid => win.openProcess(pid)
                    }
                }
            }
            Page {
                sourceComponent: Component {
                    StartupPage {
                        onMessage: t => snackbar.show(t)
                        onOpenService: (scope, name) => win.openAlert("services", scope + ":" + name)
                        onOpenServices: scope => {
                            win.visit(win.servicesPage)
                            services.item.showAtBoot(scope)
                        }
                    }
                }
            }
            Page { sourceComponent: Component { SettingsPage { onMessage: t => snackbar.show(t); pages: win.pageInfo.filter(p => p.key !== "settings") } } }
        }
    }

    SearchPalette {
        id: palette
        pageList: win.pageInfo.filter((p, i) => (i !== win.powerPage || SystemMonitor.hasPowerInfo) && (i !== win.servicesPage || Services.available))
        onOpenPage: (key, card) => win.openCard(key, card)
        onOpenProcess: pid => win.openProcess(pid)
        onOpenService: (scope, name) => {
            win.visit(win.servicesPage)
            services.item.reveal(scope, name)
        }
        onAction: (name, value) => {
            if (name === "pause") SystemMonitor.paused = !SystemMonitor.paused
            else if (name === "pick") win.pickWindow()
            else if (name === "profile") {
                const err = SystemMonitor.setPowerProfile(value)
                if (err !== "") snackbar.show(err)
            }
        }
    }
    AlertsPopup {
        id: alerts
        onPicked: (page, detail) => win.openAlert(page, detail)
        onSettingsRequested: win.openCard("settings", "alerts")
    }
    GraphBubble { }
    UsagePopup { onOpenApp: name => win.openApp(name) }
    Snackbar { id: snackbar }
}
