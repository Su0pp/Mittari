import QtQuick
import QtQuick.Controls.Basic as C
import QtQuick.Templates as T
import Mittari

// Search everything (Ctrl+K): pages, open windows, processes, drives, network interfaces,
// graphics cards, sensors, batteries, settings and a few actions, best match first.
C.Popup {
    id: root
    // [{ key, label, icon }] of the pages that can be opened
    property var pageList: []
    // Only offer windows, for choosing one when it can't be clicked
    property bool windowsOnly: false

    signal openPage(string key, string card) // card: what to scroll to, or ""
    signal openProcess(int pid)
    signal openService(string scope, string name)
    signal action(string name, var value)

    property var processes: []
    property var results: []

    function show(onlyWindows) {
        windowsOnly = onlyWindows === true
        field.text = ""
        Windows.refresh()
        if (!windowsOnly) {
            if (!ProcessModel.active) ProcessModel.refresh()
            processes = ProcessModel.all()
            Services.load()
        }
        search()
        open()
        field.focusField()
    }

    // Everything that can be found: { type, title, sub, words, icon|app, run }
    function entries(typed) {
        const out = []
        for (const w of Windows.list)
            out.push({ type: "window", title: w.title || w.app, sub: [w.app, w.workspace !== "" ? qsTr("workspace %1").arg(w.workspace) : ""].filter(s => s).join("  ·  "),
                       app: w.icon, run: () => root.openProcess(w.pid) })
        if (windowsOnly) return out

        const words = { overview: "home start", processes: "programs tasks kill", cpu: "cpu cores threads frequency",
                        memory: "ram swap zram", disks: "drives storage smart health ssd", network: "internet wifi ethernet traffic",
                        gpu: "gpu video vram", sensors: "temperature fans voltage", power: "battery energy", services: "systemd daemons units", startup: "boot time autostart login slow", settings: "preferences options" }
        const has = {}
        for (const p of pageList) {
            has[p.key] = true
            out.push({ type: "page", title: p.label, sub: "", words: words[p.key] ?? "", icon: p.icon, run: () => root.openPage(p.key, "") })
        }

        out.push({ type: "action", title: SystemMonitor.paused ? qsTr("Resume sampling") : qsTr("Pause sampling"), sub: "Ctrl+P", words: "stop freeze",
                   icon: SystemMonitor.paused ? Icons.play : Icons.pause, run: () => root.action("pause", null) })
        out.push({ type: "action", title: qsTr("Pick a window"), sub: qsTr("Click a window to find its process"), words: "click find", icon: Icons.pick,
                   run: () => root.action("pick", null) })
        for (const p of SystemMonitor.powerProfiles)
            if (p !== SystemMonitor.powerProfile)
                out.push({ type: "action", title: qsTr("Power profile: %1").arg(p === "power-saver" ? qsTr("Power saver") : p === "performance" ? qsTr("Performance") : p === "balanced" ? qsTr("Balanced") : p),
                           sub: "", words: "battery speed", icon: Icons.tune, run: () => root.action("profile", p) })

        for (const p of processes)
            out.push({ type: "process", title: p.name, sub: qsTr("PID %1  ·  %2  ·  %3").arg(p.pid).arg(p.user).arg(SystemMonitor.formatBytes(p.memory)),
                       words: p.pid + " " + p.command, app: p.icon, weight: p.memory, run: () => root.openProcess(p.pid) })
        if (has.services && typed) // hundreds of them, so only once there's something to look for
            for (const s of Services.all())
                out.push({ type: "service", title: s.title, sub: [s.stateText, s.scope === "user" ? qsTr("yours") : "", s.description].filter(t => t).join("  ·  "),
                           words: "service", icon: Icons.services, run: () => root.openService(s.scope, s.name) })
        if (has.disks)
            for (const d of SystemMonitor.disks) {
                if (Settings.hiddenDisks.includes(d.name)) continue
                out.push({ type: "drive", title: d.model, sub: [d.name, d.kind, SystemMonitor.formatBytes(d.size, 0)].join("  ·  "),
                           words: "drive disk", icon: Icons.disk, run: () => root.openPage("disks", d.name) })
                for (const v of d.volumes)
                    out.push({ type: "volume", title: v.mount, sub: qsTr("%1 free of %2  ·  %3").arg(SystemMonitor.formatBytes(v.total - v.used)).arg(SystemMonitor.formatBytes(v.total, 0)).arg(d.model),
                               words: "volume " + v.device, icon: Icons.folder, run: () => root.openPage("disks", d.name) })
            }
        if (has.network)
            for (const n of SystemMonitor.interfaces)
                if (!Settings.hiddenInterfaces.includes(n.name) && (Settings.showVirtualInterfaces || n.physical))
                    out.push({ type: "interface", title: n.name, sub: [n.kind, n.up ? qsTr("connected") : qsTr("not connected")].concat(n.ipv4.slice(0, 1)).join("  ·  "),
                               words: "network interface", icon: Icons.network, run: () => root.openPage("network", n.name) })
        if (has.gpu)
            SystemMonitor.gpuNames.forEach((g, i) => out.push({ type: "gpu", title: g, sub: "", words: "gpu graphics card", icon: Icons.gpu,
                                                                run: () => { SystemMonitor.gpuIndex = i; root.openPage("gpu", "") } }))
        if (has.sensors)
            for (const c of SystemMonitor.sensors)
                for (const r of c.readings)
                    out.push({ type: "sensor", title: r.label.charAt(0).toUpperCase() + r.label.slice(1), sub: c.title + "  ·  " + c.detail,
                               words: "sensor " + (r.kind === "temp" ? "temperature" : r.kind === "fanPercent" ? "fan" : r.kind),
                               icon: r.kind === "temp" ? Icons.thermometer : r.kind.startsWith("fan") ? Icons.fan : r.kind === "power" ? Icons.flash : Icons.pulse,
                               run: () => root.openPage("sensors", c.id) })
        if (has.power)
            for (const b of SystemMonitor.batteries)
                out.push({ type: "battery", title: qsTr("Battery %1").arg(b.name), sub: Math.round(b.percent) + " %", words: "", icon: Icons.battery, run: () => root.openPage("power", "") })

        if (has.startup) {
            out.push({ type: "setting", title: qsTr("Programs that start when you log in"), sub: qsTr("Startup"), words: "autostart startup", icon: Icons.rocket, run: () => root.openPage("startup", "programs") })
            if (Services.available)
                out.push({ type: "setting", title: qsTr("Boot time"), sub: qsTr("Startup"), words: "slow start computer seconds", icon: Icons.rocket, run: () => root.openPage("startup", "boot") })
        }
        for (const s of [
            { t: qsTr("Colour scheme"), k: "colours", w: "color theme wallpaper tokyo night" },
            { t: qsTr("Start page"), k: "startup", w: "open on" },
            { t: qsTr("Refresh interval"), k: "startup", w: "sampling speed seconds" },
            { t: qsTr("Scroll speed"), k: "startup", w: "mouse wheel touchpad" },
            { t: qsTr("Keep a history"), k: "history", w: "record background recorder week delete" },
            { t: qsTr("Alerts"), k: "alerts", w: "notifications warn hot full failed busy ignore" },
            { t: qsTr("Temperature unit"), k: "units", w: "celsius fahrenheit" },
            { t: qsTr("Size units"), k: "units", w: "kb kib bytes" },
            { t: qsTr("Warm and hot temperatures"), k: "units", w: "threshold colours" },
            { t: qsTr("Overview cards"), k: "cards", w: "size order compact wide hide" },
            { t: qsTr("Hidden pages"), k: "pages", w: "rail show hide" },
            { t: qsTr("Hidden drives and interfaces"), k: "devices", w: "show hide virtual" },
            { t: qsTr("Ask before ending or killing"), k: "processes", w: "confirm" },
            { t: qsTr("About Mittari"), k: "about", w: "version reset" }])
            out.push({ type: "setting", title: s.t, sub: "", words: s.w, icon: Icons.cog, run: () => root.openPage("settings", s.k) })
        return out
    }

    readonly property var typeInfo: ({
        page: { label: qsTr("Page"), bonus: 40, most: 20 }, action: { label: qsTr("Action"), bonus: 6, most: 6 },
        window: { label: qsTr("Window"), bonus: 9, most: 8 }, process: { label: qsTr("Process"), bonus: 7, most: 8 },
        service: { label: qsTr("Service"), bonus: 4, most: 8 },
        drive: { label: qsTr("Drive"), bonus: 6, most: 8 }, volume: { label: qsTr("Volume"), bonus: 5, most: 8 },
        "interface": { label: qsTr("Network"), bonus: 6, most: 8 }, gpu: { label: qsTr("Graphics"), bonus: 6, most: 4 },
        sensor: { label: qsTr("Sensor"), bonus: 3, most: 8 }, battery: { label: qsTr("Battery"), bonus: 5, most: 4 },
        setting: { label: qsTr("Setting"), bonus: 2, most: 6 }
    })

    function wordStart(text, i) { return i === 0 || !/[a-z0-9]/.test(text.charAt(i - 1)) }
    // How well one typed word fits: start of the title best, then a word in it, then the rest
    function fit(word, e) {
        const t = e.title.toLowerCase(), i = t.indexOf(word)
        if (i === 0) return t.length === word.length ? 130 : 100
        if (i > 0) return wordStart(t, i) ? 70 : 40
        const w = (e.words ?? "").toLowerCase(), j = w.indexOf(word)
        const inSub = e.sub.toLowerCase().includes(word) ? 35 : -1
        // A process's words are its PID and its command line, which holds all sorts of text
        if (e.type === "process" && j > 0) return Math.max(inSub, 8)
        if (j >= 0) return Math.max(inSub, wordStart(w, j) ? 55 : 12)
        return inSub
    }
    // keep: the same search again with fresher lists, so the chosen row stays chosen
    function search(keep) {
        const chosen = keep && list.currentIndex > 0 ? results[list.currentIndex] : null
        const typed = field.text.toLowerCase().split(/\s+/).filter(s => s)
        const found = []
        for (const e of entries(typed.length > 0)) {
            if (typed.length === 0) {
                // Nothing typed yet: windows and pages to choose from
                if (e.type === "window" || e.type === "page" || e.type === "action") found.push({ e: e, score: { page: 3, action: 2, window: windowsOnly ? 4 : 1 }[e.type] })
                continue
            }
            let score = 0
            for (const w of typed) {
                const f = fit(w, e)
                if (f < 0) { score = -1; break }
                score += f
            }
            if (score >= 0) found.push({ e: e, score: score / typed.length + typeInfo[e.type].bonus })
        }
        // Sorting isn't guaranteed to keep the order of equals, so the original place decides
        found.forEach((f, i) => f.i = i)
        found.sort((a, b) => b.score - a.score || (b.e.weight ?? 0) - (a.e.weight ?? 0) || a.i - b.i)
        const seen = {}
        results = found.filter(f => (seen[f.e.type] = (seen[f.e.type] ?? 0) + 1) <= (windowsOnly ? 100 : typeInfo[f.e.type].most)).slice(0, 60).map(f => f.e)
        const again = chosen ? results.findIndex(e => e.type === chosen.type && e.title === chosen.title) : -1
        list.currentIndex = Math.max(0, again)
        if (again > 0) list.positionViewAtIndex(again, ListView.Contain)
        else list.positionViewAtBeginning()
    }
    function run(i) {
        const e = results[i]
        if (!e) return
        close()
        e.run()
    }
    function move(d) {
        if (results.length === 0) return
        list.currentIndex = (list.currentIndex + d + results.length) % results.length
        list.positionViewAtIndex(list.currentIndex, ListView.Contain)
    }

    Connections {
        target: Windows
        enabled: root.visible
        function onListChanged() { root.search(true) } // the window list arrives a moment later
    }
    Connections {
        target: Services
        enabled: root.visible && !root.windowsOnly
        function onListed() { if (field.text !== "") root.search(true) }
    }

    parent: T.Overlay.overlay
    x: Math.round((parent.width - width) / 2)
    y: Math.round(Math.min(110, parent.height * 0.1))
    width: Math.min(660, parent.width - 60)
    modal: true
    focus: true
    padding: 12
    closePolicy: C.Popup.CloseOnPressOutside
    onClosed: { processes = []; results = [] }

    T.Overlay.modal: Rectangle { color: Qt.rgba(0.05, 0.05, 0.08, 0.6) }
    enter: Transition {
        NumberAnimation { property: "scale"; from: 0.94; to: 1; duration: Theme.medium; easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.springDefault }
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.fast }
    }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: Theme.fast } }

    background: Rectangle {
        radius: Theme.radiusXL
        color: Theme.surface
        border.color: Theme.outline
        border.width: 1
    }

    contentItem: Column {
        spacing: 10
        SearchField {
            id: field
            width: parent.width
            height: 48
            placeholder: root.windowsOnly ? qsTr("Choose a window") : qsTr("Search pages, windows, processes, drives, sensors, settings…")
            onTextChanged: if (root.visible) root.search()
            onDownPressed: root.move(1)
            onUpPressed: root.move(-1)
            onAccepted: root.run(list.currentIndex)
            onEscaped: root.close()
        }
        ListView {
            id: list
            width: parent.width
            height: Math.min(contentHeight, T.Overlay.overlay ? T.Overlay.overlay.height * 0.8 - 160 : 400, 494)
            clip: true
            model: root.results
            boundsBehavior: Flickable.StopAtBounds
            WheelScroll { flickable: list }

            delegate: Item {
                id: row
                required property var modelData
                required property int index
                readonly property bool chosen: ListView.isCurrentItem
                width: ListView.view.width
                height: 52
                Rectangle {
                    anchors { fill: parent; topMargin: 1; bottomMargin: 1 }
                    radius: row.chosen ? height / 2 : Theme.radiusMedium
                    color: row.chosen ? Theme.primaryContainer : Theme.text
                    opacity: row.chosen ? 1 : rowMa.containsMouse ? 0.05 : 0
                }
                Item {
                    id: badge
                    anchors { left: parent.left; leftMargin: 14; verticalCenter: parent.verticalCenter }
                    width: 28; height: 28
                    AppIcon { anchors.centerIn: parent; visible: row.modelData.icon === undefined; size: 26; name: row.modelData.app ?? ""; label: row.modelData.title }
                    Icon { anchors.centerIn: parent; visible: row.modelData.icon !== undefined; path: row.modelData.icon ?? ""; size: 22; color: row.chosen ? Theme.primaryContainerText : Theme.textDim }
                }
                Column {
                    anchors { left: badge.right; leftMargin: 14; right: kind.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
                    Text {
                        width: parent.width
                        text: row.modelData.title
                        textFormat: Text.PlainText
                        color: row.chosen ? Theme.primaryContainerText : Theme.text
                        elide: Text.ElideRight
                        font { family: Theme.font; pixelSize: Theme.textBody; weight: Font.Medium }
                    }
                    Text {
                        width: parent.width
                        visible: text !== ""
                        text: row.modelData.sub
                        textFormat: Text.PlainText
                        color: row.chosen ? Theme.tint(Theme.primaryContainerText, 0.75) : Theme.textMuted
                        elide: Text.ElideRight
                        font { family: Theme.font; pixelSize: Theme.textSmall }
                    }
                }
                Text {
                    id: kind
                    anchors { right: parent.right; rightMargin: 18; verticalCenter: parent.verticalCenter }
                    text: root.typeInfo[row.modelData.type].label
                    color: row.chosen ? Theme.primaryContainerText : Theme.textFaint
                    font { family: Theme.font; pixelSize: Theme.textSmall }
                }
                MouseArea {
                    id: rowMa
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.run(row.index)
                }
            }
        }
        Text {
            visible: root.results.length === 0
            width: parent.width
            topPadding: 18; bottomPadding: 22
            horizontalAlignment: Text.AlignHCenter
            text: root.windowsOnly && field.text === "" ? qsTr("No open windows found") : qsTr("Nothing matches “%1”").arg(field.text)
            textFormat: Text.PlainText
            color: Theme.textMuted
            font { family: Theme.font; pixelSize: Theme.textBody }
        }
    }
}
