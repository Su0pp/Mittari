import QtQuick
import QtQuick.Layouts
import Mittari

// The processor in detail: usage over the chosen range, where the time goes,
// every thread's own graph, the chip's facts and its temperature sensors.
Flickable {
    id: page
    contentHeight: col.implicitHeight + Theme.edge
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    flickDeceleration: 4000
    maximumFlickVelocity: 6000

    WheelScroll { flickable: page }

    readonly property var info: SystemMonitor.cpuInfo
    readonly property var times: SystemMonitor.cpuTimes
    readonly property var heat: SystemMonitor.throttling
    function timesText(n) { return n === 1 ? qsTr("once") : qsTr("%1 times").arg(n) }
    function ghz(mhz) { return (mhz / 1000).toFixed(mhz >= 10000 ? 1 : 2) + " GHz" }
    function perSecond(v) { return v >= 10000 ? (v / 1000).toFixed(1) + " k/s" : Math.round(v) + " /s" }

    ColumnLayout {
        id: col
        width: page.width - Theme.edge
        spacing: Theme.pad

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.pad

            // ---- Usage ----
            Card {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                Layout.preferredHeight: 470
                title: qsTr("Usage")
                subtitle: SystemMonitor.cpuName
                icon: Icons.cpu
                accent: Theme.blue
                lobes: 4; hoverLobes: 8
                value: Math.round(SystemMonitor.cpuUsage)
                unit: "%"
                caption: SystemMonitor.cpuFrequency > 0 ? page.ghz(SystemMonitor.cpuFrequency) : ""

                GraphFrame {
                    series: SystemMonitor.cpuHistory
                    usage: ["cpu"]
                    span: SystemMonitor.rangeSamples
                    color: Theme.blue
                    maxValue: 100
                }

                SectionTitle { text: qsTr("WHERE THE TIME GOES") }
                UsageBar {
                    Layout.fillWidth: true
                    implicitHeight: 12
                    segments: [
                        { value: (page.times.user ?? 0) / 100, color: Theme.blue },
                        { value: (page.times.nice ?? 0) / 100, color: Theme.cyan },
                        { value: (page.times.system ?? 0) / 100, color: Theme.purple },
                        { value: (page.times.iowait ?? 0) / 100, color: Theme.yellow },
                        { value: (page.times.irq ?? 0) / 100, color: Theme.orange },
                        { value: (page.times.steal ?? 0) / 100, color: Theme.red }
                    ]
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 18
                    Repeater {
                        model: [
                            { key: "user", label: qsTr("Programs"), color: Theme.blue },
                            { key: "nice", label: qsTr("Low priority"), color: Theme.cyan },
                            { key: "system", label: qsTr("Kernel"), color: Theme.purple },
                            { key: "iowait", label: qsTr("Waiting for disk"), color: Theme.yellow },
                            { key: "irq", label: qsTr("Interrupts"), color: Theme.orange },
                            { key: "steal", label: qsTr("Taken by host"), color: Theme.red }
                        ]
                        Legend {
                            visible: modelData.key !== "steal" || (page.times.steal ?? 0) > 0.05
                            color: modelData.color
                            label: modelData.label
                            value: (page.times[modelData.key] ?? 0).toFixed(1) + " %"
                        }
                    }
                }
            }

            // ---- About ----
            Card {
                Layout.preferredWidth: 380
                Layout.alignment: Qt.AlignTop
                Layout.preferredHeight: 470
                title: qsTr("About")
                subtitle: [page.info.vendor, page.info.architecture].filter(s => s).join("  ·  ")
                icon: Icons.info
                accent: Theme.cyan
                lobes: 7; hoverLobes: 11

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    Fact {
                        icon: Icons.chip
                        label: qsTr("Cores")
                        value: page.info.performanceCores > 0
                               ? qsTr("%1  (%2 performance + %3 efficient)").arg(page.info.cores).arg(page.info.performanceCores).arg(page.info.efficientCores)
                               : String(page.info.cores ?? "")
                    }
                    Fact { icon: Icons.threads; label: qsTr("Threads"); value: String(page.info.threads ?? "") }
                    Fact { visible: (page.info.sockets ?? 1) > 1; icon: Icons.cpu; label: qsTr("Sockets"); value: String(page.info.sockets ?? "") }
                    Fact { visible: (page.info.caches ?? "") !== ""; icon: Icons.layers; label: qsTr("Cache"); value: page.info.caches ?? "" }
                    Fact {
                        visible: (page.info.maxFrequency ?? 0) > 0
                        icon: Icons.speed
                        label: qsTr("Frequency")
                        value: page.ghz(page.info.minFrequency ?? 0) + " – " + page.ghz(page.info.maxFrequency ?? 0)
                               + ((page.info.baseFrequency ?? 0) > 0 ? "\n" + qsTr("base %1").arg(page.ghz(page.info.baseFrequency)) : "")
                    }
                    Fact {
                        visible: (page.info.driver ?? "") !== ""
                        icon: Icons.tune
                        label: qsTr("Scaling")
                        value: [page.info.driver, SystemMonitor.cpuGovernor, SystemMonitor.cpuEnergyPreference].filter(s => s).join("  ·  ")
                    }
                    Fact { visible: (page.info.virtualization ?? "") !== ""; icon: Icons.layers; label: qsTr("Virtualization"); value: page.info.virtualization ?? "" }
                    Fact { visible: (page.info.microcode ?? "") !== ""; icon: Icons.chip; label: qsTr("Microcode"); value: page.info.microcode ?? "" }

                    Rectangle { Layout.fillWidth: true; Layout.topMargin: 4; Layout.bottomMargin: 4; height: 1; color: Theme.outlineDim }

                    Fact { icon: Icons.pulse; label: qsTr("Context switches"); value: page.perSecond(SystemMonitor.contextSwitches) }
                    Fact { icon: Icons.flash; label: qsTr("Interrupts"); value: page.perSecond(SystemMonitor.interrupts) }
                    Fact { icon: Icons.processes; label: qsTr("New processes"); value: page.perSecond(SystemMonitor.forks) }
                    Fact { icon: Icons.clock; label: qsTr("Load"); value: SystemMonitor.loadAverage }
                }
                Item { Layout.fillHeight: true }
            }
        }

        // ---- Threads ----
        Card {
            id: threadsCard
            Layout.fillWidth: true
            title: qsTr("Threads")
            subtitle: qsTr("Each logical processor on its own")
            icon: Icons.threads
            accent: Theme.blue
            lobes: 6; hoverLobes: 9

            GridLayout {
                id: tiles
                Layout.fillWidth: true
                columns: Math.max(2, Math.floor((threadsCard.width - Theme.edge * 2 + columnSpacing) / (200 + columnSpacing)))
                columnSpacing: 10
                rowSpacing: 10

                Repeater {
                    model: SystemMonitor.threadCount
                    Rectangle {
                        id: tile
                        readonly property real u: SystemMonitor.coreUsages[index] ?? 0
                        readonly property string kind: SystemMonitor.coreKinds[index] ?? ""
                        readonly property color accent: kind === "E" ? Theme.purple : Theme.blue
                        Layout.fillWidth: true
                        Layout.preferredWidth: 200
                        implicitHeight: 112
                        radius: Theme.radiusLarge
                        color: Theme.surfaceHigh

                        RowLayout {
                            id: tileHead
                            anchors { top: parent.top; left: parent.left; right: parent.right; margins: 12 }
                            spacing: 6
                            Text {
                                text: qsTr("CPU %1").arg(index)
                                color: Theme.textDim
                                font { family: Theme.font; pixelSize: Theme.textSmall; weight: Font.Medium }
                            }
                            Rectangle {
                                visible: tile.kind !== ""
                                implicitWidth: 18; implicitHeight: 16; radius: 8
                                color: Theme.tint(tile.accent, 0.2)
                                Text { anchors.centerIn: parent; text: tile.kind; color: tile.accent; font { family: Theme.font; pixelSize: 10; weight: Font.Bold } }
                            }
                            Item { Layout.fillWidth: true }
                            Text {
                                text: Math.round(tile.u) + " %"
                                color: Theme.text
                                font { family: Theme.font; pixelSize: Theme.textBody; weight: Font.Medium }
                            }
                        }
                        Graph {
                            id: tileGraph
                            anchors { top: tileHead.bottom; topMargin: 6; left: parent.left; right: parent.right; bottom: freq.top; leftMargin: 10; rightMargin: 10; bottomMargin: 4 }
                            series: SystemMonitor.series("core:" + index)
                            span: SystemMonitor.rangeSamples
                            color: tile.accent
                            maxValue: 100
                            lineWidth: 1.8
                        }
                        GraphHover { target: tileGraph; format: v => v.toFixed(1) + " %"; zoomable: true }
                        Text {
                            id: freq
                            anchors { bottom: parent.bottom; left: parent.left; margins: 10; leftMargin: 12 }
                            text: (SystemMonitor.coreFrequencies[index] ?? 0) > 0 ? page.ghz(SystemMonitor.coreFrequencies[index]) : ""
                            color: Theme.textMuted
                            font { family: Theme.font; pixelSize: 11 }
                        }
                    }
                }
            }
        }

        // ---- Slowed down by heat (Intel's counters) ----
        Card {
            visible: page.heat.supported === true
            Layout.fillWidth: true
            title: qsTr("Slowed down by heat")
            subtitle: page.heat.lastMinute > 0 ? qsTr("Happening now: the processor lowers its speed to cool down")
                    : page.heat.sinceStart > 0 ? qsTr("Not right now. Last at %1").arg(Qt.formatDateTime(new Date(page.heat.last), "hh:mm:ss"))
                    : page.heat.sinceBoot > 0 ? qsTr("Not while Mittari has been open")
                    : qsTr("Never since the computer started")
            icon: Icons.speed
            accent: page.heat.lastMinute > 0 ? Theme.red : page.heat.sinceStart > 0 ? Theme.yellow : Theme.green
            lobes: 5; hoverLobes: 8

            Flow {
                Layout.fillWidth: true
                spacing: 8
                StatChip {
                    icon: Icons.timer
                    label: qsTr("Last minute")
                    value: page.timesText(page.heat.lastMinute ?? 0)
                    valueColor: page.heat.lastMinute > 0 ? Theme.red : Theme.text
                }
                StatChip { icon: Icons.history; label: qsTr("Since Mittari opened"); value: page.timesText(page.heat.sinceStart ?? 0) }
                StatChip { icon: Icons.power; label: qsTr("Since the computer started"); value: page.timesText(page.heat.sinceBoot ?? 0) }
                StatChip {
                    visible: (page.heat.seconds ?? -1) >= 0
                    icon: Icons.clock
                    label: qsTr("Time spent slowed down")
                    value: page.heat.seconds < 60 ? qsTr("%1 s").arg((page.heat.seconds ?? 0).toFixed(1)) : SystemMonitor.formatDuration(page.heat.seconds ?? 0)
                }
            }
        }

        // ---- Temperatures ----
        Card {
            id: tempCard
            visible: SystemMonitor.cpuTemperatures.length > 0
            Layout.fillWidth: true
            title: qsTr("Temperatures")
            subtitle: qsTr("%1 sensors").arg(SystemMonitor.cpuTemperatures.length)
            icon: Icons.thermometer
            accent: Theme.tempColor(SystemMonitor.cpuTemperature)
            lobes: 9; hoverLobes: 5
            value: SystemMonitor.cpuTemperature >= 0 ? Theme.tempValue(SystemMonitor.cpuTemperature) : ""
            unit: Theme.tempUnit

            GridLayout {
                Layout.fillWidth: true
                columns: Math.max(1, Math.floor((tempCard.width - Theme.edge * 2) / 280))
                columnSpacing: 24
                rowSpacing: 10
                Repeater {
                    model: SystemMonitor.cpuTemperatures.length
                    RowLayout {
                        readonly property var modelData: SystemMonitor.cpuTemperatures[index] ?? ({ label: "", value: 0 })
                        Layout.fillWidth: true
                        spacing: 10
                        Text {
                            Layout.preferredWidth: 96
                            text: modelData.label
                            color: Theme.textDim
                            elide: Text.ElideRight
                            font { family: Theme.font; pixelSize: Theme.textSmall }
                        }
                        UsageBar {
                            Layout.fillWidth: true
                            implicitHeight: 8
                            gap: 3
                            segments: [{ value: modelData.value / 100, color: Theme.tempColor(modelData.value) }]
                        }
                        Text {
                            Layout.preferredWidth: 44
                            horizontalAlignment: Text.AlignRight
                            text: Theme.temp(modelData.value)
                            color: Theme.tempColor(modelData.value)
                            font { family: Theme.font; pixelSize: Theme.textSmall; weight: Font.Medium }
                        }
                    }
                }
            }
        }
    }
}
