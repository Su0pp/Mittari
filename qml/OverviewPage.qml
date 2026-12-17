import QtQuick
import QtQuick.Layouts
import Mittari

// Everything at a glance: CPU, memory, GPU, disks and network.
Item {
    id: page
    readonly property bool wide: width >= 1080

    function pct(a, b) { return b > 0 ? a / b : 0 }

    Flickable {
        id: flick
        anchors.fill: parent
        contentHeight: grid.height + Theme.edge
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        flickDeceleration: 4000
        maximumFlickVelocity: 6000

        GridLayout {
            id: grid
            x: 0
            width: flick.width - Theme.edge
            height: Math.max(implicitHeight, flick.height - Theme.edge)
            columns: page.wide ? 3 : 2
            rowSpacing: Theme.pad
            columnSpacing: Theme.pad

            // ---- CPU ----
            Card {
                Layout.columnSpan: 2
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 2
                Layout.minimumHeight: 380
                title: qsTr("Processor")
                subtitle: SystemMonitor.cpuName + "  ·  " + qsTr("%1 threads").arg(SystemMonitor.threadCount)
                icon: Icons.cpu
                accent: Theme.blue
                lobes: 4; hoverLobes: 8
                value: Math.round(SystemMonitor.cpuUsage)
                unit: "%"
                caption: SystemMonitor.cpuFrequency > 0 ? qsTr("%1 GHz").arg((SystemMonitor.cpuFrequency / 1000).toFixed(2)) : ""

                GraphFrame {
                    series: SystemMonitor.cpuHistory
                    color: Theme.blue
                    maxValue: 100
                }

                CoreBars {
                    Layout.fillWidth: true
                    usages: SystemMonitor.coreUsages
                    kinds: SystemMonitor.coreKinds
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    StatChip {
                        icon: Icons.thermometer
                        iconColor: Theme.tempColor(SystemMonitor.cpuTemperature)
                        label: qsTr("Temperature")
                        value: SystemMonitor.cpuTemperature >= 0 ? Theme.temp(SystemMonitor.cpuTemperature) : "–"
                        valueColor: Theme.tempColor(SystemMonitor.cpuTemperature)
                    }
                    StatChip {
                        visible: SystemMonitor.cpuFrequency > 0
                        icon: Icons.speed
                        label: qsTr("Frequency")
                        value: SystemMonitor.cpuMaxFrequency > 0
                               ? qsTr("%1 / %2 GHz").arg((SystemMonitor.cpuFrequency / 1000).toFixed(2)).arg((SystemMonitor.cpuMaxFrequency / 1000).toFixed(1))
                               : qsTr("%1 GHz").arg((SystemMonitor.cpuFrequency / 1000).toFixed(2))
                    }
                    StatChip {
                        icon: Icons.clock
                        label: qsTr("Load")
                        value: SystemMonitor.loadAverage
                    }
                    StatChip {
                        icon: Icons.chip
                        label: qsTr("Processes")
                        value: qsTr("%1  ·  %2 threads").arg(SystemMonitor.processCount).arg(SystemMonitor.taskCount)
                    }
                    Row {
                        visible: SystemMonitor.coreKinds.indexOf("E") >= 0
                        height: 32
                        spacing: 14
                        leftPadding: 6
                        Legend { anchors.verticalCenter: parent.verticalCenter; color: Theme.blue; label: qsTr("Performance cores"); value: ""; height: 16 }
                        Legend { anchors.verticalCenter: parent.verticalCenter; color: Theme.purple; label: qsTr("Efficient cores"); value: ""; height: 16 }
                    }
                }
            }

            // ---- Memory ----
            Card {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 1
                Layout.minimumHeight: page.wide ? 380 : 340
                title: qsTr("Memory")
                subtitle: qsTr("%1 installed").arg(SystemMonitor.formatBytes(SystemMonitor.memTotal, 0))
                icon: Icons.memory
                accent: Theme.purple
                lobes: 8; hoverLobes: 5
                value: Math.round(100 * page.pct(SystemMonitor.memUsed, SystemMonitor.memTotal))
                unit: "%"
                caption: qsTr("%1 of %2").arg(SystemMonitor.formatBytes(SystemMonitor.memUsed)).arg(SystemMonitor.formatBytes(SystemMonitor.memTotal))

                GraphFrame {
                    series: SystemMonitor.memHistory
                    color: Theme.purple
                    maxValue: 100
                }

                UsageBar {
                    Layout.fillWidth: true
                    implicitHeight: 12
                    segments: [
                        { value: page.pct(SystemMonitor.memUsed, SystemMonitor.memTotal), color: Theme.purple },
                        { value: page.pct(SystemMonitor.memCache, SystemMonitor.memTotal), color: Theme.secondaryContainer }
                    ]
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12
                    Legend { Layout.fillWidth: true; color: Theme.purple; label: qsTr("In use"); value: SystemMonitor.formatBytes(SystemMonitor.memUsed) }
                    Legend { Layout.fillWidth: true; color: Theme.secondaryContainer; label: qsTr("Cache"); value: SystemMonitor.formatBytes(SystemMonitor.memCache) }
                    Legend { Layout.fillWidth: true; color: Theme.surfaceHighest; label: qsTr("Free"); value: SystemMonitor.formatBytes(SystemMonitor.memFree) }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    RowLayout {
                        Layout.fillWidth: true
                        Icon { path: Icons.swap; size: 16; color: Theme.textMuted }
                        Text {
                            Layout.fillWidth: true
                            text: qsTr("Swap")
                            color: Theme.textMuted
                            font { family: Theme.font; pixelSize: Theme.textSmall }
                        }
                        Text {
                            text: SystemMonitor.swapTotal > 0
                                  ? qsTr("%1 of %2").arg(SystemMonitor.formatBytes(SystemMonitor.swapUsed)).arg(SystemMonitor.formatBytes(SystemMonitor.swapTotal))
                                  : qsTr("No swap")
                            color: Theme.textDim
                            font { family: Theme.font; pixelSize: Theme.textSmall; weight: Font.Medium }
                        }
                    }
                    UsageBar {
                        Layout.fillWidth: true
                        visible: SystemMonitor.swapTotal > 0
                        implicitHeight: 6
                        gap: 3
                        segments: [{ value: page.pct(SystemMonitor.swapUsed, SystemMonitor.swapTotal), color: Theme.purple }]
                    }
                }
            }

            // ---- GPU ----
            Card {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 1
                Layout.minimumHeight: 340
                title: qsTr("Graphics")
                subtitle: SystemMonitor.gpuAvailable ? SystemMonitor.gpuName : qsTr("No GPU found")
                icon: Icons.gpu
                accent: Theme.green
                lobes: 6; hoverLobes: 10
                value: SystemMonitor.gpuAvailable ? Math.round(SystemMonitor.gpuUsage) : ""
                unit: "%"
                caption: SystemMonitor.gpuClock >= 0 ? qsTr("%1 MHz").arg(Math.round(SystemMonitor.gpuClock)) : ""

                GraphFrame {
                    visible: SystemMonitor.gpuAvailable
                    series: SystemMonitor.gpuHistory
                    color: Theme.green
                    maxValue: 100
                }

                ColumnLayout {
                    visible: SystemMonitor.gpuAvailable && SystemMonitor.gpuMemTotal > 0
                    Layout.fillWidth: true
                    spacing: 6
                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            Layout.fillWidth: true
                            text: qsTr("Video memory")
                            color: Theme.textMuted
                            font { family: Theme.font; pixelSize: Theme.textSmall }
                        }
                        Text {
                            text: qsTr("%1 of %2").arg(SystemMonitor.formatBytes(SystemMonitor.gpuMemUsed)).arg(SystemMonitor.formatBytes(SystemMonitor.gpuMemTotal))
                            color: Theme.textDim
                            font { family: Theme.font; pixelSize: Theme.textSmall; weight: Font.Medium }
                        }
                    }
                    UsageBar {
                        Layout.fillWidth: true
                        segments: [{ value: page.pct(SystemMonitor.gpuMemUsed, SystemMonitor.gpuMemTotal), color: Theme.green }]
                    }
                }

                Flow {
                    visible: SystemMonitor.gpuAvailable
                    Layout.fillWidth: true
                    spacing: 8
                    StatChip {
                        visible: SystemMonitor.gpuTemperature >= 0
                        icon: Icons.thermometer
                        iconColor: Theme.tempColor(SystemMonitor.gpuTemperature)
                        value: SystemMonitor.gpuTemperature >= 0 ? Theme.temp(SystemMonitor.gpuTemperature) : "–"
                        valueColor: Theme.tempColor(SystemMonitor.gpuTemperature)
                    }
                    StatChip {
                        visible: SystemMonitor.gpuPower >= 0
                        icon: Icons.flash
                        value: SystemMonitor.gpuPowerLimit > 0
                               ? qsTr("%1 / %2 W").arg(Math.round(SystemMonitor.gpuPower)).arg(Math.round(SystemMonitor.gpuPowerLimit))
                               : qsTr("%1 W").arg(Math.round(SystemMonitor.gpuPower))
                    }
                    StatChip {
                        visible: SystemMonitor.gpuFan >= 0
                        icon: Icons.fan
                        value: Math.round(SystemMonitor.gpuFan) + " %"
                    }
                }

                // Without NVML
                Item {
                    visible: !SystemMonitor.gpuAvailable
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Column {
                        anchors.centerIn: parent
                        width: parent.width
                        spacing: 12
                        ExpressiveShape {
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: 72; height: 72
                            color: Theme.surfaceHighest
                            lobesA: 6; depthA: 0.1
                            Icon { anchors.centerIn: parent; path: Icons.gpu; size: 30; color: Theme.textFaint }
                        }
                        Text {
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.WordWrap
                            text: qsTr("Nothing in /sys/class/drm looks like a graphics card. NVIDIA cards also need the driver's NVML library (libnvidia-ml.so.1).")
                            color: Theme.textMuted
                            font { family: Theme.font; pixelSize: Theme.textSmall }
                        }
                    }
                }
            }

            // ---- Disks ----
            Card {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 1
                Layout.minimumHeight: 340
                title: qsTr("Disks")
                subtitle: {
                    const n = SystemMonitor.diskNames.filter(d => !Settings.hiddenDisks.includes(d)).length
                    return n === 1 ? qsTr("1 drive") : qsTr("%1 drives").arg(n)
                }
                icon: Icons.disk
                accent: Theme.yellow
                lobes: 12; hoverLobes: 7

                GraphFrame {
                    series: SystemMonitor.diskReadHistory
                    series2: SystemMonitor.diskWriteHistory
                    color: Theme.yellow
                    color2: Theme.orange
                    mirrored: true
                    minScale: 1024 * 1024
                    binaryScale: true
                    formatScale: v => SystemMonitor.formatRate(v)
                }

                RowLayout {
                    Layout.fillWidth: true
                    Legend { Layout.fillWidth: true; large: true; color: Theme.yellow; label: qsTr("Read"); value: SystemMonitor.formatRate(SystemMonitor.diskRead) }
                    Legend { Layout.fillWidth: true; large: true; color: Theme.orange; label: qsTr("Write"); value: SystemMonitor.formatRate(SystemMonitor.diskWrite) }
                }

                Repeater {
                    model: SystemMonitor.volumes.filter(v => !Settings.hiddenDisks.includes(v.disk)).slice(0, 3)
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        readonly property real frac: page.pct(modelData.used, modelData.total)
                        RowLayout {
                            Layout.fillWidth: true
                            Text {
                                Layout.fillWidth: true
                                text: modelData.mount
                                color: Theme.textDim
                                elide: Text.ElideMiddle
                                font { family: Theme.font; pixelSize: Theme.textSmall; weight: Font.Medium }
                            }
                            Text {
                                text: qsTr("%1 free of %2").arg(SystemMonitor.formatBytes(modelData.total - modelData.used)).arg(SystemMonitor.formatBytes(modelData.total, 0))
                                color: Theme.textMuted
                                font { family: Theme.font; pixelSize: Theme.textSmall }
                            }
                        }
                        UsageBar {
                            Layout.fillWidth: true
                            implicitHeight: 8
                            gap: 3
                            segments: [{ value: parent.frac, color: parent.frac > 0.9 ? Theme.red : Theme.yellow }]
                        }
                    }
                }
            }

            // ---- Network ----
            Card {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 1
                Layout.minimumHeight: 340
                title: qsTr("Network")
                subtitle: SystemMonitor.netInterface !== "" ? SystemMonitor.netInterface : qsTr("Not connected")
                icon: Icons.network
                accent: Theme.cyan
                lobes: 5; hoverLobes: 9

                GraphFrame {
                    series: SystemMonitor.netDownHistory
                    series2: SystemMonitor.netUpHistory
                    color: Theme.cyan
                    color2: Theme.purple
                    mirrored: true
                    minScale: 128 * 1024
                    binaryScale: true
                    formatScale: v => SystemMonitor.formatRate(v)
                }

                RowLayout {
                    Layout.fillWidth: true
                    Legend { Layout.fillWidth: true; large: true; color: Theme.cyan; label: qsTr("Download"); value: SystemMonitor.formatRate(SystemMonitor.netDown) }
                    Legend { Layout.fillWidth: true; large: true; color: Theme.purple; label: qsTr("Upload"); value: SystemMonitor.formatRate(SystemMonitor.netUp) }
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    StatChip { icon: Icons.down; iconColor: Theme.cyan; label: qsTr("Received"); value: SystemMonitor.formatBytes(SystemMonitor.netTotalDown) }
                    StatChip { icon: Icons.up; iconColor: Theme.purple; label: qsTr("Sent"); value: SystemMonitor.formatBytes(SystemMonitor.netTotalUp) }
                }
            }
        }
    }
}
