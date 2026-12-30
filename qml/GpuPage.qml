import QtQuick
import QtQuick.Layouts
import Mittari

// The chosen GPU in detail: usage and engines, video memory, temperatures, power,
// fan and clocks, and which programs are using it. A switcher shows when there's
// more than one GPU.
Flickable {
    id: page
    signal openProcess(int pid)

    contentHeight: col.implicitHeight + Theme.edge
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    flickDeceleration: 4000
    maximumFlickVelocity: 6000

    WheelScroll { flickable: page }

    readonly property var g: SystemMonitor.gpus[SystemMonitor.gpuIndex] ?? ({})
    readonly property string gid: g.id ?? ""
    readonly property bool hasVram: (g.memTotal ?? -1) > 0
    function mhz(v) { return v >= 1000 ? (v / 1000).toFixed(2) + " GHz" : Math.round(v) + " MHz" }
    function watts(v) { return v >= 100 ? Math.round(v) + " W" : v.toFixed(1) + " W" }

    // Engine bars: fdinfo engines (AMD/Intel), or NVIDIA's encoder/decoder
    readonly property var engineList: {
        const l = []
        for (const e of (g.engines ?? [])) l.push({ name: e.name, value: e.value })
        if ((g.encoder ?? -1) >= 0) l.push({ name: qsTr("Video encode"), value: g.encoder })
        if ((g.decoder ?? -1) >= 0) l.push({ name: qsTr("Video decode"), value: g.decoder })
        if ((g.memBusy ?? -1) >= 0) l.push({ name: qsTr("Memory controller"), value: g.memBusy })
        return l
    }

    readonly property var meters: [
        { label: qsTr("Power"), v: g.power ?? -1, max: g.powerLimit ?? -1, color: Theme.yellow,
          text: (g.power ?? -1) >= 0 ? watts(g.power) + ((g.powerLimit ?? -1) > 0 ? " / " + watts(g.powerLimit) : "") : "" },
        { label: qsTr("Core clock"), v: g.clock ?? -1, max: g.clockMax ?? -1, color: Theme.green,
          text: (g.clock ?? -1) > 0 ? mhz(g.clock) : "" },
        { label: qsTr("Memory clock"), v: g.memClock ?? -1, max: g.memClockMax ?? -1, color: Theme.purple,
          text: (g.memClock ?? -1) > 0 ? mhz(g.memClock) : "" }
    ]

    ColumnLayout {
        id: col
        width: page.width - Theme.edge
        spacing: Theme.pad

        // No GPU at all
        Card {
            visible: !SystemMonitor.gpuAvailable
            Layout.fillWidth: true
            Layout.preferredHeight: 260
            title: qsTr("No GPU found")
            subtitle: qsTr("Nothing in /sys/class/drm looks like a graphics card")
            icon: Icons.gpu
            accent: Theme.textFaint
            lobes: 6
        }

        // GPU switcher
        Flow {
            visible: SystemMonitor.gpuNames.length > 1
            Layout.fillWidth: true
            spacing: 8
            Repeater {
                model: SystemMonitor.gpuNames
                FilterChip {
                    text: modelData
                    icon: Icons.gpu
                    checked: index === SystemMonitor.gpuIndex
                    onToggled: SystemMonitor.gpuIndex = index
                }
            }
        }

        RowLayout {
            visible: SystemMonitor.gpuAvailable
            Layout.fillWidth: true
            spacing: Theme.pad

            // ---- Usage ----
            Card {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                Layout.preferredHeight: 440
                title: page.g.name ?? ""
                subtitle: [page.g.integrated ? qsTr("Integrated") : qsTr("Discrete"),
                           page.g.driver, page.g.driverVersion].filter(s => s).join("  ·  ")
                icon: Icons.gpu
                accent: Theme.green
                lobes: 6; hoverLobes: 10
                value: Math.round(Math.max(0, page.g.usage ?? 0))
                unit: "%"
                caption: (page.g.clock ?? -1) > 0 ? page.mhz(page.g.clock) : ""

                GraphFrame {
                    series: SystemMonitor.series("gpu:" + page.gid + ":usage")
                    usage: ["gpu:" + page.gid + ":usage"]
                    span: SystemMonitor.rangeSamples
                    color: Theme.green
                    maxValue: 100
                }

                SectionTitle { visible: page.engineList.length > 0; text: qsTr("ENGINES") }
                GridLayout {
                    visible: page.engineList.length > 0
                    Layout.fillWidth: true
                    columns: 2
                    columnSpacing: 24
                    rowSpacing: 8
                    Repeater {
                        model: page.engineList.length
                        RowLayout {
                            readonly property var e: page.engineList[index] ?? ({ name: "", value: 0 })
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            spacing: 10
                            Text {
                                Layout.preferredWidth: 118
                                text: parent.e.name
                                color: Theme.textDim
                                elide: Text.ElideRight
                                font { family: Theme.font; pixelSize: Theme.textSmall }
                            }
                            UsageBar {
                                Layout.fillWidth: true
                                implicitHeight: 8
                                gap: 3
                                segments: [{ value: parent.e.value / 100, color: Theme.green }]
                            }
                            Text {
                                Layout.preferredWidth: 38
                                horizontalAlignment: Text.AlignRight
                                text: Math.round(parent.e.value) + " %"
                                color: Theme.text
                                font { family: Theme.font; pixelSize: Theme.textSmall; weight: Font.Medium }
                            }
                        }
                    }
                }
            }

            // ---- About ----
            Card {
                Layout.preferredWidth: 380
                Layout.alignment: Qt.AlignTop
                Layout.preferredHeight: 440
                title: qsTr("About")
                subtitle: page.g.vendor ?? ""
                icon: Icons.info
                accent: Theme.cyan
                lobes: 7; hoverLobes: 11

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    Fact { icon: Icons.chip; label: qsTr("Driver"); value: [page.g.driver, page.g.driverVersion].filter(s => s).join("  ") }
                    Fact { icon: Icons.gpu; label: qsTr("Type"); value: page.g.integrated ? qsTr("Integrated, shares system memory") : qsTr("Discrete card") }
                    Fact { icon: Icons.memory; visible: page.hasVram; label: qsTr("Video memory"); value: SystemMonitor.formatBytes(page.g.memTotal ?? 0, 0) }
                    Fact {
                        visible: (page.g.pcieMax ?? "") !== ""
                        icon: Icons.speed
                        label: qsTr("Bus")
                        value: (page.g.pcieCurrent ?? "") !== "" && page.g.pcieCurrent !== page.g.pcieMax
                               ? qsTr("%1 now, up to %2").arg(page.g.pcieCurrent).arg(page.g.pcieMax)
                               : (page.g.pcieMax ?? "")
                    }
                    Fact { icon: Icons.folder; label: qsTr("PCI slot"); value: page.g.id ?? "" }
                    Fact {
                        visible: (page.g.clockMax ?? -1) > 0
                        icon: Icons.speed
                        label: qsTr("Max clocks")
                        value: page.mhz(page.g.clockMax ?? 0) + ((page.g.memClockMax ?? -1) > 0 ? qsTr("  ·  memory %1").arg(page.mhz(page.g.memClockMax)) : "")
                    }
                    Fact { visible: (page.g.powerLimit ?? -1) > 0; icon: Icons.flash; label: qsTr("Power limit"); value: page.watts(page.g.powerLimit ?? 0) }
                }
                Item { Layout.fillHeight: true }
            }
        }

        RowLayout {
            visible: SystemMonitor.gpuAvailable
            Layout.fillWidth: true
            spacing: Theme.pad

            // ---- Memory ----
            Card {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.fillHeight: true
                Layout.minimumHeight: 330
                title: qsTr("Video memory")
                subtitle: page.hasVram
                          ? qsTr("%1 of %2").arg(SystemMonitor.formatBytes(page.g.memUsed ?? 0)).arg(SystemMonitor.formatBytes(page.g.memTotal ?? 0))
                          : qsTr("Uses system memory")
                icon: Icons.memory
                accent: Theme.purple
                lobes: 8; hoverLobes: 5
                value: page.hasVram ? Math.round(100 * (page.g.memUsed ?? 0) / page.g.memTotal) : ""
                unit: "%"

                GraphFrame {
                    visible: page.hasVram || (page.g.memUsed ?? -1) >= 0
                    series: SystemMonitor.series("gpu:" + page.gid + ":memory")
                    span: SystemMonitor.rangeSamples
                    color: Theme.purple
                    maxValue: page.hasVram ? page.g.memTotal : 0
                    minScale: 256 * 1024 * 1024
                    binaryScale: true
                    formatScale: v => SystemMonitor.formatBytes(v, 0)
                    formatValue: v => SystemMonitor.formatBytes(v)
                }
                ColumnLayout {
                    visible: (page.g.sharedTotal ?? -1) > 0
                    Layout.fillWidth: true
                    spacing: 6
                    RowLayout {
                        Layout.fillWidth: true
                        Text { Layout.fillWidth: true; text: qsTr("System memory in use by the GPU"); color: Theme.textMuted; font { family: Theme.font; pixelSize: Theme.textSmall } }
                        Text {
                            text: qsTr("%1 of %2").arg(SystemMonitor.formatBytes(page.g.sharedUsed ?? 0)).arg(SystemMonitor.formatBytes(page.g.sharedTotal ?? 0))
                            color: Theme.textDim
                            font { family: Theme.font; pixelSize: Theme.textSmall; weight: Font.Medium }
                        }
                    }
                    UsageBar {
                        Layout.fillWidth: true
                        implicitHeight: 6
                        gap: 3
                        segments: [{ value: (page.g.sharedUsed ?? 0) / Math.max(1, page.g.sharedTotal ?? 1), color: Theme.purple }]
                    }
                }
                Text {
                    visible: !page.hasVram && (page.g.memUsed ?? -1) < 0
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    wrapMode: Text.WordWrap
                    text: qsTr("Integrated graphics borrow memory from the system; it's counted on the Memory page.")
                    color: Theme.textMuted
                    font { family: Theme.font; pixelSize: Theme.textSmall }
                }
            }

            // ---- Sensors ----
            Card {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.fillHeight: true
                Layout.minimumHeight: 330
                title: qsTr("Temperature and power")
                subtitle: (page.g.temperature ?? -1) < 0 && (page.g.power ?? -1) < 0 ? qsTr("This GPU doesn't report them") : ""
                icon: Icons.thermometer
                accent: Theme.tempColor(page.g.temperature ?? -1)
                lobes: 9; hoverLobes: 5
                value: (page.g.temperature ?? -1) >= 0 ? Theme.tempValue(page.g.temperature) : ""
                unit: Theme.tempUnit

                GraphFrame {
                    visible: (page.g.temperature ?? -1) >= 0
                    Layout.minimumHeight: 70
                    series: SystemMonitor.series("gpu:" + page.gid + ":temp")
                    span: SystemMonitor.rangeSamples
                    color: Theme.tempColor(page.g.temperature ?? -1)
                    maxValue: 100
                    formatScale: v => Theme.temp(v)
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    StatChip {
                        visible: (page.g.hotspot ?? -1) >= 0
                        icon: Icons.thermometer
                        label: qsTr("Hotspot")
                        value: Theme.temp(page.g.hotspot ?? 0)
                        valueColor: Theme.tempColor(page.g.hotspot ?? -1)
                    }
                    StatChip {
                        visible: (page.g.memTemperature ?? -1) >= 0
                        icon: Icons.thermometer
                        label: qsTr("Memory")
                        value: Theme.temp(page.g.memTemperature ?? 0)
                        valueColor: Theme.tempColor(page.g.memTemperature ?? -1)
                    }
                    StatChip {
                        visible: (page.g.fan ?? -1) >= 0 || (page.g.fanRpm ?? -1) >= 0
                        icon: Icons.fan
                        label: qsTr("Fan")
                        value: [(page.g.fan ?? -1) >= 0 ? Math.round(page.g.fan) + " %" : "",
                                (page.g.fanRpm ?? -1) >= 0 ? Math.round(page.g.fanRpm) + " RPM" : ""].filter(s => s).join("  ·  ")
                    }
                }

                // Power and clocks as meters against their limits
                Repeater {
                    model: page.meters.length
                    ColumnLayout {
                        readonly property var modelData: page.meters[index]
                        visible: modelData.v >= 0 && modelData.text !== ""
                        Layout.fillWidth: true
                        spacing: 6
                        RowLayout {
                            Layout.fillWidth: true
                            Text { Layout.fillWidth: true; text: modelData.label; color: Theme.textMuted; font { family: Theme.font; pixelSize: Theme.textSmall } }
                            Text { text: modelData.text; color: Theme.textDim; font { family: Theme.font; pixelSize: Theme.textSmall; weight: Font.Medium } }
                        }
                        UsageBar {
                            visible: modelData.max > 0
                            Layout.fillWidth: true
                            implicitHeight: 6
                            gap: 3
                            segments: [{ value: modelData.v / Math.max(1, modelData.max), color: modelData.color }]
                        }
                    }
                }
                Item { Layout.fillHeight: true }
            }
        }

        // ---- Programs ----
        Card {
            visible: SystemMonitor.gpuAvailable
            Layout.fillWidth: true
            title: qsTr("Programs using this GPU")
            subtitle: SystemMonitor.gpuProcesses.length === 0 ? qsTr("None that Mittari can see") : qsTr("Click one to see it in Processes")
            icon: Icons.processes
            accent: Theme.green
            lobes: 5; hoverLobes: 8

            Repeater {
                model: SystemMonitor.gpuProcesses.length
                Item {
                    id: prow
                    readonly property var p: SystemMonitor.gpuProcesses[index] ?? ({ pid: 0, name: "", icon: "", memory: -1, usage: -1 })
                    Layout.fillWidth: true
                    implicitHeight: 44
                    Rectangle {
                        anchors.fill: parent
                        radius: Theme.radiusMedium
                        color: Theme.text
                        opacity: pma.pressed ? 0.1 : pma.containsMouse ? 0.05 : 0
                    }
                    RowLayout {
                        anchors { fill: parent; leftMargin: 10; rightMargin: 12 }
                        spacing: 12
                        AppIcon { size: 24; name: prow.p.icon; label: prow.p.name }
                        Text {
                            Layout.fillWidth: true
                            text: prow.p.name
                            color: Theme.text
                            elide: Text.ElideRight
                            font { family: Theme.font; pixelSize: Theme.textBody }
                        }
                        Text {
                            visible: prow.p.usage >= 0
                            Layout.preferredWidth: 80
                            horizontalAlignment: Text.AlignRight
                            text: prow.p.usage.toFixed(1) + " %"
                            color: prow.p.usage > 0.05 ? Theme.text : Theme.textFaint
                            font { family: Theme.font; pixelSize: Theme.textSmall + 1 }
                        }
                        Text {
                            Layout.preferredWidth: 100
                            horizontalAlignment: Text.AlignRight
                            text: prow.p.memory >= 0 ? SystemMonitor.formatBytes(prow.p.memory) : "–"
                            color: Theme.text
                            font { family: Theme.font; pixelSize: Theme.textSmall + 1 }
                        }
                        Text {
                            Layout.preferredWidth: 70
                            horizontalAlignment: Text.AlignRight
                            text: prow.p.pid
                            color: Theme.textMuted
                            font { family: Theme.font; pixelSize: Theme.textSmall + 1 }
                        }
                    }
                    MouseArea {
                        id: pma
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: page.openProcess(prow.p.pid)
                    }
                }
            }
        }
    }
}
