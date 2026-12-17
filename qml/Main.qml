import QtQuick
import QtQuick.Window
import QtQuick.Layouts
import Mittari

Window {
    id: win
    width: 1240
    height: 900
    minimumWidth: 880
    minimumHeight: 600
    visible: true
    title: "Mittari"
    color: Theme.bg

    readonly property bool wide: width >= 1180

    // "12.4 MB/s" → ["12.4", "MB/s"]
    function splitRate(bytes) {
        const s = SystemMonitor.formatRate(bytes)
        const i = s.indexOf(" ")
        return i < 0 ? [s, ""] : [s.slice(0, i), s.slice(i + 1)]
    }
    function pct(a, b) { return b > 0 ? a / b : 0 }

    Shortcut { sequence: "Space"; onActivated: SystemMonitor.paused = !SystemMonitor.paused }
    Shortcut { sequences: [StandardKey.Quit, "Ctrl+W"]; onActivated: Qt.quit() }

    // ---- Header ----
    Item {
        id: header
        anchors { top: parent.top; left: parent.left; right: parent.right; margins: Theme.edge }
        height: 56

        ExpressiveShape {
            id: logo
            width: 52; height: 52
            anchors.verticalCenter: parent.verticalCenter
            color: Theme.primaryContainer
            lobesA: 12; depthA: 0.06
            Icon { anchors.centerIn: parent; path: Icons.speed; size: 26; color: Theme.primaryContainerText }
        }

        Column {
            anchors { left: logo.right; leftMargin: 14; verticalCenter: parent.verticalCenter; right: controls.left; rightMargin: 16 }
            spacing: 2
            Text {
                text: "Mittari"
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
                tip: SystemMonitor.paused ? qsTr("Resume (Space)") : qsTr("Pause (Space)")
                onClicked: SystemMonitor.paused = !SystemMonitor.paused
            }
        }
    }

    // ---- Overview ----
    Flickable {
        id: flick
        anchors { top: header.bottom; topMargin: Theme.edge; left: parent.left; right: parent.right; bottom: parent.bottom }
        contentHeight: grid.height + Theme.edge
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        flickDeceleration: 4000
        maximumFlickVelocity: 6000

        GridLayout {
            id: grid
            x: Theme.edge
            width: flick.width - Theme.edge * 2
            height: Math.max(implicitHeight, flick.height - Theme.edge)
            columns: win.wide ? 3 : 2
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
                        value: SystemMonitor.cpuTemperature >= 0 ? Math.round(SystemMonitor.cpuTemperature) + " °C" : "–"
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
                Layout.minimumHeight: win.wide ? 380 : 340
                title: qsTr("Memory")
                subtitle: qsTr("%1 installed").arg(SystemMonitor.formatBytes(SystemMonitor.memTotal, 0))
                icon: Icons.memory
                accent: Theme.purple
                lobes: 8; hoverLobes: 5
                value: Math.round(100 * win.pct(SystemMonitor.memUsed, SystemMonitor.memTotal))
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
                        { value: win.pct(SystemMonitor.memUsed, SystemMonitor.memTotal), color: Theme.purple },
                        { value: win.pct(SystemMonitor.memCache, SystemMonitor.memTotal), color: Theme.secondaryContainer }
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
                        segments: [{ value: win.pct(SystemMonitor.swapUsed, SystemMonitor.swapTotal), color: Theme.purple }]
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
                subtitle: SystemMonitor.gpuAvailable ? SystemMonitor.gpuName : qsTr("No NVIDIA GPU found")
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
                    visible: SystemMonitor.gpuAvailable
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
                        segments: [{ value: win.pct(SystemMonitor.gpuMemUsed, SystemMonitor.gpuMemTotal), color: Theme.green }]
                    }
                }

                Flow {
                    visible: SystemMonitor.gpuAvailable
                    Layout.fillWidth: true
                    spacing: 8
                    StatChip {
                        icon: Icons.thermometer
                        iconColor: Theme.tempColor(SystemMonitor.gpuTemperature)
                        value: SystemMonitor.gpuTemperature >= 0 ? Math.round(SystemMonitor.gpuTemperature) + " °C" : "–"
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
                            text: qsTr("Mittari reads NVIDIA cards through the driver's NVML library (libnvidia-ml.so.1), which wasn't found.")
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
                subtitle: SystemMonitor.volumes.length === 1 ? qsTr("1 drive") : qsTr("%1 drives").arg(SystemMonitor.volumes.length)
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
                    model: SystemMonitor.volumes.slice(0, 3)
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        readonly property real frac: win.pct(modelData.used, modelData.total)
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
