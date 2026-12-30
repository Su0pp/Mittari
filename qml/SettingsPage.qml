import QtQuick
import QtQuick.Layouts
import Mittari

// Preferences: colours, startup and sampling, units, temperature colours,
// which pages, drives and interfaces show, and processes.
Flickable {
    id: page
    // [{ key, label, icon }] of the pages that can be hidden or started on
    property var pages: []
    signal message(string text)
    // The recorder may have written since
    onVisibleChanged: if (visible) SystemMonitor.history.refreshInfo()

    contentHeight: col.implicitHeight + Theme.edge
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    flickDeceleration: 4000
    maximumFlickVelocity: 6000

    WheelScroll { flickable: page }

    // Cards this machine can show (no Battery card without a battery)
    readonly property var cardList: Settings.overviewOrder.filter(k => k !== "battery" || SystemMonitor.batteryNames.length > 0)
    // Swaps a card with its visible neighbour, skipping cards this machine doesn't show
    function moveCard(key, delta) {
        const other = cardList[cardList.indexOf(key) + delta]
        if (!other) return
        const order = Settings.overviewOrder.slice()
        const i = order.indexOf(key), j = order.indexOf(other)
        order[i] = other
        order[j] = key
        Settings.overviewOrder = order
    }
    readonly property var cardInfo: ({
        cpu: { label: qsTr("Processor"), icon: Icons.cpu },
        memory: { label: qsTr("Memory"), icon: Icons.memory },
        gpu: { label: qsTr("Graphics"), icon: Icons.gpu },
        disks: { label: qsTr("Disks"), icon: Icons.disk },
        network: { label: qsTr("Network"), icon: Icons.network },
        battery: { label: qsTr("Battery"), icon: Icons.battery }
    })
    readonly property var swatchNames: ["bg", "surface", "surfaceHighest", "blue", "cyan", "purple", "green", "yellow", "orange", "red"]

    ColumnLayout {
        id: col
        width: Math.min(page.width - Theme.edge, 980)
        spacing: Theme.pad

        // ---- Appearance ----
        Card {
            Layout.fillWidth: true
            cardKey: "colours"
            title: qsTr("Colours")
            subtitle: ColorScheme.fromWallpaper ? qsTr("Following your wallpaper, like Kansio and Kuva") : qsTr("Tokyo Night")
            icon: Icons.layers
            accent: Theme.blue
            lobes: 9; hoverLobes: 6

            SettingRow {
                title: qsTr("Colour scheme")
                description: qsTr("Wallpaper turns Tokyo Night towards the colours of the wallpaper NewShell or hyprpaper set on this screen.")
                Segmented {
                    options: [{ label: qsTr("Wallpaper"), value: "wallpaper" }, { label: qsTr("Tokyo Night"), value: "tokyonight" }]
                    current: Settings.colorMode
                    onPicked: v => Settings.colorMode = v
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: page.swatchNames
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 34
                        radius: index === 0 ? 17 : Theme.radiusSmall
                        color: Theme[modelData]
                        border.width: index < 3 ? 1 : 0
                        border.color: Theme.outline
                    }
                }
            }
            Text {
                Layout.fillWidth: true
                visible: Settings.colorMode === "wallpaper"
                text: ColorScheme.wallpaper !== "" ? qsTr("Wallpaper: %1").arg(ColorScheme.wallpaper)
                                                   : qsTr("No wallpaper found, so Tokyo Night is used.")
                color: Theme.textFaint
                elide: Text.ElideMiddle
                font { family: Theme.font; pixelSize: Theme.textSmall }
            }
        }

        // ---- Startup and sampling ----
        Card {
            Layout.fillWidth: true
            cardKey: "startup"
            title: qsTr("Startup, sampling and scrolling")
            icon: Icons.timer
            accent: Theme.cyan
            lobes: 5; hoverLobes: 10

            SettingRow {
                title: qsTr("Open on")
                description: qsTr("The page Mittari shows when it starts. Flags like --processes still win.")
                Flow {
                    width: Math.min(560, page.width * 0.5)
                    spacing: 6
                    Repeater {
                        model: [{ key: "last", label: qsTr("Last used") }].concat(page.pages)
                        FilterChip {
                            text: modelData.label
                            checked: Settings.startPage === modelData.key
                            onToggled: Settings.startPage = modelData.key
                        }
                    }
                }
            }
            SettingRow {
                title: qsTr("Refresh every")
                description: qsTr("Shorter is smoother; longer uses a little less CPU.")
                Segmented {
                    options: [{ label: "0.5 s", value: 500 }, { label: "1 s", value: 1000 }, { label: "2 s", value: 2000 }, { label: "5 s", value: 5000 }]
                    current: SystemMonitor.interval
                    onPicked: v => SystemMonitor.interval = v
                }
            }
            SettingRow {
                title: qsTr("Scroll speed  ·  %1×").arg(Settings.scrollSpeed.toFixed(2).replace(/\.?0+$/, ""))
                description: qsTr("How far one turn of the mouse wheel moves pages and lists. Touchpads follow it too.")
                Slider {
                    width: 280
                    from: 0.5; to: 3; stepSize: 0.25
                    value: Settings.scrollSpeed
                    onMoved: v => Settings.scrollSpeed = v
                }
            }
            SettingRow {
                title: qsTr("Detail pages show")
                description: qsTr("How far back the graphs on the Processor, Memory, Disks, Network, Graphics and Sensors pages reach.")
                Segmented {
                    options: [{ label: "2 min", value: 120 }, { label: "10 min", value: 600 }, { label: "30 min", value: 1800 }, { label: "1 h", value: 3600 }, { label: "24 h", value: 86400 }, { label: "7 d", value: 604800 }]
                    current: SystemMonitor.range
                    onPicked: v => SystemMonitor.range = v
                }
            }
        }

        // ---- History ----
        Card {
            id: historyCard
            readonly property var h: SystemMonitor.history
            Layout.fillWidth: true
            cardKey: "history"
            title: qsTr("History")
            subtitle: h.since > 0 ? [qsTr("Since %1").arg(Qt.formatDateTime(new Date(h.since), "d MMM, hh:mm")),
                                        qsTr("%1 on disk").arg(SystemMonitor.formatBytes(h.bytes))].join("  ·  ")
                                     : qsTr("Nothing on disk yet")
            icon: Icons.history
            accent: Theme.purple
            lobes: 7; hoverLobes: 12

            SettingRow {
                title: qsTr("Keep a history")
                description: qsTr("One average per minute for every graph, for a week, so they survive a restart, and the names of the programs that used most. Battery health is kept for good.")
                Switch {
                    checked: historyCard.h.enabled
                    onToggled: historyCard.h.enabled = !checked
                }
            }
            SettingRow {
                title: qsTr("Record in the background")
                description: !Services.available ? qsTr("Needs systemd. Without it, Mittari only records while its window is open.")
                           : historyCard.h.recorder ? qsTr("On: recording and sending alerts from login to logout, also without this window.")
                           : qsTr("Off: there are gaps for whenever Mittari isn't open. This starts a small recorder when you log in, without a window.")
                Switch {
                    enabled: Services.available && historyCard.h.enabled && !historyCard.h.recorderBusy
                    checked: historyCard.h.recorder
                    onToggled: historyCard.h.setRecorder(!checked)
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                Button {
                    kind: "text"
                    icon: Icons.end
                    text: qsTr("Delete history")
                    enabled: historyCard.h.since > 0
                    onClicked: resetDialog.ask(qsTr("Delete the history?"),
                                               qsTr("The last week's graphs, the programs behind them and all recorded battery health are removed. This can't be undone."),
                                               qsTr("Delete"), () => { historyCard.h.clear(); page.message(qsTr("History deleted")) })
                }
            }
            Connections {
                target: historyCard.h
                function onRecorderFinished(on, error) {
                    page.message(error !== "" ? qsTr("The recorder couldn't be started. %1").arg(error)
                                              : on ? qsTr("Recording in the background") : qsTr("Background recording is off"))
                }
            }
        }

        // ---- Alerts ----
        Card {
            id: alertsCard
            readonly property var a: SystemMonitor.alerts
            readonly property var o: a.options
            Layout.fillWidth: true
            cardKey: "alerts"
            title: qsTr("Alerts")
            subtitle: !o.enabled ? qsTr("Off")
                    : SystemMonitor.history.recorder ? qsTr("Also while this window is closed, from the background recorder")
                    : qsTr("Only while Mittari is open. Record in the background to always get them.")
            icon: Icons.bell
            accent: Theme.red
            lobes: 8; hoverLobes: 5

            // A row with a level to set and a switch
            component Rule: SettingRow {
                id: rule
                property string key
                property string levelKey
                property real from: 50
                property real to: 100
                property real step: 1
                visible: alertsCard.o.enabled
                Row {
                    spacing: 16
                    Slider {
                        visible: rule.levelKey !== "" && alertsCard.o[rule.key]
                        anchors.verticalCenter: parent.verticalCenter
                        width: 200
                        from: rule.from; to: rule.to; stepSize: rule.step
                        value: rule.levelKey !== "" ? alertsCard.o[rule.levelKey] : 0
                        accent: alertsCard.accent
                        onMoved: v => alertsCard.a.set(rule.levelKey, v)
                    }
                    Switch {
                        anchors.verticalCenter: parent.verticalCenter
                        checked: alertsCard.o[rule.key]
                        onToggled: alertsCard.a.set(rule.key, !checked)
                    }
                }
            }

            SettingRow {
                title: qsTr("Send notifications")
                description: qsTr("When something needs a look. Clicking one opens the right page, and the bell at the top lists the latest.")
                Switch {
                    checked: alertsCard.o.enabled
                    onToggled: alertsCard.a.set("enabled", !checked)
                }
            }
            Rule {
                icon: Icons.cpu
                key: "program"; levelKey: "programPercent"
                from: 10; to: 100; step: 5
                title: qsTr("A program keeps the processor busy")
                description: alertsCard.o.program ? qsTr("It uses %1 % of the whole processor or more on average").arg(alertsCard.o.programPercent) : ""
            }
            SettingRow {
                visible: alertsCard.o.enabled && alertsCard.o.program
                Layout.leftMargin: 34
                title: qsTr("…for this long")
                Segmented {
                    options: [1, 5, 10, 20, 30].map(m => ({ label: qsTr("%1 min").arg(m), value: m }))
                    current: alertsCard.o.programMinutes
                    onPicked: v => alertsCard.a.set("programMinutes", v)
                }
            }
            SettingRow {
                visible: alertsCard.o.enabled && alertsCard.o.program
                Layout.leftMargin: 34
                title: qsTr("…games too")
                description: qsTr("Steam and Wine games are left out otherwise")
                Switch {
                    checked: alertsCard.o.programGames
                    onToggled: alertsCard.a.set("programGames", !checked)
                }
            }
            ColumnLayout {
                visible: alertsCard.o.enabled && alertsCard.o.program && alertsCard.o.ignored.length > 0
                Layout.fillWidth: true
                Layout.leftMargin: 34
                spacing: 8
                Text {
                    text: qsTr("Never for these. Click one to get alerts for it again.")
                    color: Theme.textMuted
                    font { family: Theme.font; pixelSize: Theme.textSmall }
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 6
                    Repeater {
                        model: alertsCard.o.ignored
                        FilterChip {
                            text: modelData
                            icon: Icons.close
                            onToggled: alertsCard.a.ignore(modelData, false)
                        }
                    }
                }
            }
            Rule {
                icon: Icons.memory
                key: "memory"; levelKey: "memoryPercent"
                title: qsTr("Memory is almost full")
                description: alertsCard.o.memory ? qsTr("%1 % or more in use for half a minute").arg(alertsCard.o.memoryPercent) : ""
            }
            Rule {
                icon: Icons.thermometer
                key: "cpuHeat"; levelKey: "cpuDegrees"
                from: 60; to: 105
                title: qsTr("The processor is hot")
                description: alertsCard.o.cpuHeat ? qsTr("%1 or more for a minute").arg(Theme.temp(alertsCard.o.cpuDegrees)) : ""
            }
            Rule {
                icon: Icons.gpu
                key: "gpuHeat"; levelKey: "gpuDegrees"
                from: 60; to: 105
                title: qsTr("A graphics card is hot")
                description: alertsCard.o.gpuHeat ? qsTr("%1 or more for a minute").arg(Theme.temp(alertsCard.o.gpuDegrees)) : ""
            }
            Rule {
                icon: Icons.disk
                key: "space"; levelKey: "spacePercent"
                title: qsTr("A drive is almost full")
                description: alertsCard.o.space ? qsTr("%1 % or more in use, once for each time it fills up").arg(alertsCard.o.spacePercent) : ""
            }
            Rule {
                icon: Icons.heart
                key: "health"
                title: qsTr("A drive's health gets worse")
                description: qsTr("From its SMART data, which needs udisks2")
            }
            Rule {
                visible: alertsCard.o.enabled && Services.available
                icon: Icons.services
                key: "services"
                title: qsTr("A service fails")
                description: qsTr("One of the system's or your own")
            }
            RowLayout {
                visible: alertsCard.o.enabled
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                Button {
                    kind: "text"
                    icon: Icons.bell
                    text: qsTr("Send a test")
                    onClicked: alertsCard.a.test()
                }
            }
        }

        // ---- Units and temperatures ----
        Card {
            Layout.fillWidth: true
            cardKey: "units"
            title: qsTr("Units and temperatures")
            icon: Icons.thermometer
            accent: Theme.tempColor(SystemMonitor.cpuTemperature)
            lobes: 7; hoverLobes: 4

            SettingRow {
                title: qsTr("Temperature")
                Segmented {
                    options: [{ label: "°C", value: "C" }, { label: "°F", value: "F" }]
                    current: Settings.tempUnit
                    onPicked: v => Settings.tempUnit = v
                }
            }
            SettingRow {
                title: qsTr("Sizes")
                description: Settings.sizeUnits === "decimal" ? qsTr("1 kB = 1000 bytes, like disk makers and GNOME count")
                           : Settings.sizeUnits === "iec" ? qsTr("1 KiB = 1024 bytes, with the IEC names")
                           : qsTr("1 KB = 1024 bytes, as most Linux tools show")
                Segmented {
                    options: [{ label: "KB · 1024", value: "binary" }, { label: "kB · 1000", value: "decimal" }, { label: "KiB", value: "iec" }]
                    current: Settings.sizeUnits
                    onPicked: v => Settings.sizeUnits = v
                }
            }
            SettingRow {
                title: qsTr("Warm from %1").arg(Theme.temp(Settings.tempWarm))
                description: qsTr("Temperatures turn yellow from here")
                Slider {
                    width: 280
                    from: 30; to: 100
                    value: Settings.tempWarm
                    accent: Theme.yellow
                    onMoved: v => Settings.tempWarm = Math.min(v, Settings.tempHot - 1)
                }
            }
            SettingRow {
                title: qsTr("Hot from %1").arg(Theme.temp(Settings.tempHot))
                description: qsTr("…and red from here")
                Slider {
                    width: 280
                    from: 40; to: 110
                    value: Settings.tempHot
                    accent: Theme.red
                    onMoved: v => Settings.tempHot = Math.max(v, Settings.tempWarm + 1)
                }
            }
            // Preview of the three colours
            UsageBar {
                Layout.fillWidth: true
                implicitHeight: 10
                trackColor: "transparent"
                segments: [
                    { value: (Settings.tempWarm - 20) / 90, color: Theme.green },
                    { value: (Settings.tempHot - Settings.tempWarm) / 90, color: Theme.yellow },
                    { value: (110 - Settings.tempHot) / 90, color: Theme.red }
                ]
            }
        }

        // ---- Overview cards ----
        Card {
            Layout.fillWidth: true
            cardKey: "cards"
            title: qsTr("Overview cards")
            subtitle: qsTr("Choose which cards the overview shows, how big and in what order")
            icon: Icons.overview
            accent: Theme.blue
            lobes: 4; hoverLobes: 8

            Repeater {
                model: page.cardList
                RowLayout {
                    id: cardRow
                    required property string modelData
                    required property int index
                    readonly property var info: page.cardInfo[modelData] ?? ({ label: modelData, icon: Icons.overview })
                    readonly property bool on: !Settings.hiddenCards.includes(modelData)
                    Layout.fillWidth: true
                    spacing: 12

                    Rectangle {
                        implicitWidth: 28; implicitHeight: 28; radius: 14
                        color: cardRow.on ? Theme.primaryContainer : Theme.surfaceHighest
                        Text {
                            anchors.centerIn: parent
                            text: cardRow.index + 1
                            color: cardRow.on ? Theme.primaryContainerText : Theme.textFaint
                            font { family: Theme.font; pixelSize: Theme.textSmall; weight: Font.DemiBold }
                        }
                    }
                    Icon { path: cardRow.info.icon; size: 20; color: cardRow.on ? Theme.textDim : Theme.textFaint }
                    Text {
                        Layout.fillWidth: true
                        text: cardRow.info.label
                        color: cardRow.on ? Theme.text : Theme.textMuted
                        font { family: Theme.font; pixelSize: Theme.textBody }
                    }
                    Segmented {
                        enabled: cardRow.on
                        opacity: enabled ? 1 : 0.38
                        options: [{ label: qsTr("Compact"), value: "compact" }, { label: qsTr("Normal"), value: "normal" }, { label: qsTr("Wide"), value: "wide" }]
                        current: Settings.cardSizes[cardRow.modelData]
                        onPicked: v => Settings.setCardSize(cardRow.modelData, v)
                    }
                    IconButton {
                        size: 34; iconSize: 18
                        icon: Icons.sortUp
                        enabled: cardRow.index > 0
                        tip: qsTr("Move up")
                        onClicked: page.moveCard(cardRow.modelData, -1)
                    }
                    IconButton {
                        size: 34; iconSize: 18
                        icon: Icons.sortDown
                        enabled: cardRow.index < page.cardList.length - 1
                        tip: qsTr("Move down")
                        onClicked: page.moveCard(cardRow.modelData, 1)
                    }
                    Switch {
                        Layout.leftMargin: 8
                        checked: cardRow.on
                        onToggled: Settings.setHidden("cards", cardRow.modelData, checked)
                    }
                }
            }
            Text {
                Layout.fillWidth: true
                text: qsTr("Compact is one short row without a graph; wide takes two columns. Compact cards share their own rows, and the last card in a row stretches to fill it.")
                color: Theme.textFaint
                wrapMode: Text.WordWrap
                font { family: Theme.font; pixelSize: Theme.textSmall }
            }
        }

        // ---- Pages ----
        Card {
            Layout.fillWidth: true
            cardKey: "pages"
            title: qsTr("Pages")
            subtitle: qsTr("Hide the ones you don't use from the rail")
            icon: Icons.overview
            accent: Theme.purple
            lobes: 8; hoverLobes: 12

            GridLayout {
                Layout.fillWidth: true
                columns: 2
                columnSpacing: 32
                rowSpacing: 12
                Repeater {
                    model: page.pages.filter(p => p.key !== "overview")
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        spacing: 12
                        Icon { path: modelData.icon; size: 20; color: Theme.textMuted }
                        Text {
                            Layout.fillWidth: true
                            text: modelData.label
                            color: Theme.text
                            font { family: Theme.font; pixelSize: Theme.textBody }
                        }
                        Switch {
                            checked: !Settings.hiddenPages.includes(modelData.key)
                            onToggled: Settings.setHidden("pages", modelData.key, checked)
                        }
                    }
                }
            }
        }

        // ---- Devices ----
        Card {
            Layout.fillWidth: true
            cardKey: "devices"
            title: qsTr("Drives and interfaces")
            subtitle: qsTr("Hidden ones still count in the overview's totals")
            icon: Icons.disk
            accent: Theme.yellow
            lobes: 12; hoverLobes: 6

            SectionTitle { text: qsTr("DRIVES") }
            Repeater {
                model: SystemMonitor.diskNames
                RowLayout {
                    readonly property var d: SystemMonitor.disks.find(x => x.name === modelData) ?? ({ model: "", kind: "", size: 0 })
                    Layout.fillWidth: true
                    spacing: 12
                    Icon { path: Icons.disk; size: 20; color: Theme.textMuted }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Text { Layout.fillWidth: true; text: parent.parent.d.model; color: Theme.text; elide: Text.ElideRight; font { family: Theme.font; pixelSize: Theme.textBody } }
                        Text {
                            Layout.fillWidth: true
                            text: [modelData, parent.parent.d.kind, SystemMonitor.formatBytes(parent.parent.d.size, 0)].join("  ·  ")
                            color: Theme.textMuted
                            font { family: Theme.font; pixelSize: Theme.textSmall }
                        }
                    }
                    Switch {
                        checked: !Settings.hiddenDisks.includes(modelData)
                        onToggled: Settings.setHidden("disks", modelData, checked)
                    }
                }
            }

            SectionTitle { text: qsTr("NETWORK INTERFACES") }
            SettingRow {
                icon: Icons.virtualNet
                title: qsTr("Show virtual interfaces")
                description: qsTr("VPNs, bridges and containers")
                Switch {
                    checked: Settings.showVirtualInterfaces
                    onToggled: Settings.showVirtualInterfaces = !checked
                }
            }
            Repeater {
                model: SystemMonitor.interfaceNames.filter(n => Settings.showVirtualInterfaces || !SystemMonitor.virtualInterfaces.includes(n))
                RowLayout {
                    readonly property var i: SystemMonitor.interfaces.find(x => x.name === modelData) ?? ({ kind: "" })
                    Layout.fillWidth: true
                    spacing: 12
                    Icon { path: Icons.network; size: 20; color: Theme.textMuted }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Text { Layout.fillWidth: true; text: modelData; color: Theme.text; font { family: Theme.font; pixelSize: Theme.textBody } }
                        Text { Layout.fillWidth: true; text: parent.parent.i.kind; color: Theme.textMuted; font { family: Theme.font; pixelSize: Theme.textSmall } }
                    }
                    Switch {
                        checked: !Settings.hiddenInterfaces.includes(modelData)
                        onToggled: Settings.setHidden("interfaces", modelData, checked)
                    }
                }
            }
        }

        // ---- Processes ----
        Card {
            Layout.fillWidth: true
            cardKey: "processes"
            title: qsTr("Processes")
            icon: Icons.processes
            accent: Theme.orange
            lobes: 6; hoverLobes: 9

            SettingRow {
                icon: Icons.warning
                title: qsTr("Ask before ending or killing")
                description: qsTr("Show a confirmation first. Pausing never asks.")
                Switch {
                    checked: Settings.confirmEnd
                    onToggled: Settings.confirmEnd = !checked
                }
            }
        }

        // ---- About ----
        Card {
            Layout.fillWidth: true
            cardKey: "about"
            title: qsTr("About Mittari")
            subtitle: qsTr("Version %1  ·  Qt %2").arg(Settings.version).arg(Settings.qtVersion)
            icon: Icons.speed
            accent: Theme.blue
            lobes: 12; hoverLobes: 8

            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: qsTr("A system monitor in Tokyo Night with Material 3 Expressive shapes, a sibling of Kansio and Kuva. "
                           + "Run mittari --dump to print everything it reads, for bug reports.")
                color: Theme.textDim
                font { family: Theme.font; pixelSize: Theme.textSmall }
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                Button {
                    kind: "text"
                    icon: Icons.history
                    text: qsTr("Reset settings")
                    onClicked: resetDialog.ask(qsTr("Reset all settings?"),
                                               qsTr("Colours, units, startup page, hidden pages and devices, and alerts go back to their defaults."),
                                               qsTr("Reset"), () => { Settings.resetAll(); SystemMonitor.alerts.reset() })
                }
            }
        }
    }

    ConfirmDialog {
        id: resetDialog
        icon: Icons.history
        accent: Theme.orange
    }
}
