import QtQuick
import QtQuick.Layouts
import Mittari

// Memory in detail: usage over time, what it's being used for, swap and zram.
Flickable {
    id: page
    contentHeight: col.implicitHeight + Theme.edge
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    flickDeceleration: 4000
    maximumFlickVelocity: 6000

    WheelScroll { flickable: page }

    readonly property var m: SystemMonitor.memInfo
    readonly property real total: m.total ?? 0
    function b(v) { return SystemMonitor.formatBytes(v ?? 0) }
    function frac(v) { return page.total > 0 ? (v ?? 0) / page.total : 0 }

    // What the memory holds, adding up to the total
    readonly property real apps: Math.max(0, (m.anon ?? 0))
    readonly property real shared: Math.max(0, (m.shmem ?? 0))
    readonly property real cache: Math.max(0, (m.cached ?? 0) - (m.shmem ?? 0) + (m.buffers ?? 0))
    readonly property real kernel: (m.slab ?? 0) + (m.kernelStack ?? 0) + (m.pageTables ?? 0)
    readonly property real free: m.free ?? 0
    readonly property real other: Math.max(0, total - apps - shared - cache - kernel - free)
    readonly property var parts: [
        { label: qsTr("Programs"), value: apps, color: Theme.purple, note: qsTr("What running programs have asked for") },
        { label: qsTr("Shared"), value: shared, color: Theme.magenta, note: qsTr("Shared memory and files in RAM (tmpfs)") },
        { label: qsTr("Kernel"), value: kernel, color: Theme.blue, note: qsTr("The system's own tables and buffers") },
        { label: qsTr("Other"), value: other, color: Theme.textFaint, note: qsTr("Drivers, graphics and the rest") },
        { label: qsTr("Cache"), value: cache, color: Theme.secondaryContainer, note: qsTr("Files kept for speed, given back when needed") },
        { label: qsTr("Free"), value: free, color: Theme.surfaceHighest, note: qsTr("Not used at all") }
    ]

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
                Layout.preferredHeight: 400
                title: qsTr("Usage")
                subtitle: qsTr("%1 installed  ·  %2 available").arg(SystemMonitor.formatBytes(page.total, 0)).arg(page.b(page.m.available))
                icon: Icons.memory
                accent: Theme.purple
                lobes: 8; hoverLobes: 5
                value: Math.round(100 * page.frac(SystemMonitor.memUsed))
                unit: "%"
                caption: qsTr("%1 of %2").arg(page.b(SystemMonitor.memUsed)).arg(page.b(page.total))

                GraphFrame {
                    series: SystemMonitor.memHistory
                    usage: ["memory"]
                    span: SystemMonitor.rangeSamples
                    color: Theme.purple
                    maxValue: 100
                }
            }

            // ---- Swap ----
            Card {
                Layout.preferredWidth: 400
                Layout.alignment: Qt.AlignTop
                Layout.preferredHeight: 400
                title: qsTr("Swap")
                subtitle: SystemMonitor.swapTotal > 0
                          ? qsTr("%1 of %2").arg(page.b(SystemMonitor.swapUsed)).arg(page.b(SystemMonitor.swapTotal))
                          : qsTr("None set up")
                icon: Icons.swap
                accent: Theme.cyan
                lobes: 5; hoverLobes: 10
                value: SystemMonitor.swapTotal > 0 ? Math.round(100 * SystemMonitor.swapUsed / SystemMonitor.swapTotal) : ""
                unit: "%"

                GraphFrame {
                    visible: SystemMonitor.swapTotal > 0
                    Layout.minimumHeight: 90
                    series: SystemMonitor.swapHistory
                    span: SystemMonitor.rangeSamples
                    color: Theme.cyan
                    maxValue: 100
                }

                Repeater {
                    model: SystemMonitor.swapNames
                    ColumnLayout {
                        id: swapItem
                        required property string modelData
                        readonly property var sw: SystemMonitor.swaps.find(x => x.name === modelData) ?? ({ name: modelData, type: "", size: 0, used: 0 })
                        Layout.fillWidth: true
                        spacing: 6
                        readonly property var zr: sw.zram
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Text {
                                Layout.fillWidth: true
                                text: swapItem.sw.name
                                color: Theme.textDim
                                elide: Text.ElideMiddle
                                font { family: Theme.font; pixelSize: Theme.textSmall; weight: Font.Medium }
                            }
                            Rectangle {
                                implicitWidth: kindText.implicitWidth + 14; implicitHeight: 20; radius: 10
                                color: Theme.tint(Theme.cyan, 0.15)
                                Text {
                                    id: kindText
                                    anchors.centerIn: parent
                                    text: swapItem.zr ? "zram · " + swapItem.zr.algorithm : swapItem.sw.type
                                    color: Theme.cyan
                                    font { family: Theme.font; pixelSize: 11; weight: Font.Medium }
                                }
                            }
                            Text {
                                text: qsTr("%1 of %2").arg(page.b(swapItem.sw.used)).arg(page.b(swapItem.sw.size))
                                color: Theme.textMuted
                                font { family: Theme.font; pixelSize: Theme.textSmall }
                            }
                        }
                        UsageBar {
                            Layout.fillWidth: true
                            implicitHeight: 8
                            gap: 3
                            segments: [{ value: swapItem.sw.size > 0 ? swapItem.sw.used / swapItem.sw.size : 0, color: Theme.cyan }]
                        }
                        Text {
                            visible: !!swapItem.zr && swapItem.zr.original > 0
                            text: swapItem.zr ? qsTr("%1 squeezed into %2 of memory  (%3×)")
                                             .arg(page.b(swapItem.zr.original)).arg(page.b(swapItem.zr.memory))
                                             .arg((swapItem.zr.original / Math.max(1, swapItem.zr.memory)).toFixed(1)) : ""
                            color: Theme.textMuted
                            font { family: Theme.font; pixelSize: 11 }
                        }
                    }
                }

                Item {
                    visible: SystemMonitor.swapTotal <= 0
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Text {
                        anchors.centerIn: parent
                        width: parent.width
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        text: qsTr("No swap space or zram. When memory runs out, programs may be closed by the system.")
                        color: Theme.textMuted
                        font { family: Theme.font; pixelSize: Theme.textSmall }
                    }
                }
                Item { Layout.fillHeight: true; visible: SystemMonitor.swapTotal > 0 }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.pad

            // ---- Composition ----
            Card {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                Layout.fillHeight: true
                title: qsTr("What's in memory")
                subtitle: qsTr("Cache and free memory count as available")
                icon: Icons.layers
                accent: Theme.purple
                lobes: 10; hoverLobes: 6

                UsageBar {
                    Layout.fillWidth: true
                    implicitHeight: 22
                    gap: 4
                    trackColor: "transparent"
                    segments: page.parts.map(p => ({ value: page.frac(p.value), color: p.color }))
                }

                GridLayout {
                    id: partsGrid
                    Layout.fillWidth: true
                    Layout.topMargin: 4
                    columns: page.width > 1100 ? 3 : 2
                    columnSpacing: 20
                    rowSpacing: 14
                    Repeater {
                        model: page.parts.length
                        ColumnLayout {
                            readonly property var modelData: page.parts[index]
                            Layout.alignment: Qt.AlignTop
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            spacing: 2
                            Legend {
                                color: modelData.color
                                label: modelData.label
                                value: page.b(modelData.value) + "   " + Math.round(100 * page.frac(modelData.value)) + " %"
                            }
                            Text {
                                Layout.fillWidth: true
                                leftPadding: 14
                                text: modelData.note
                                color: Theme.textFaint
                                wrapMode: Text.WordWrap
                                font { family: Theme.font; pixelSize: 11 }
                            }
                        }
                    }
                }
            }

            // ---- Details ----
            Card {
                Layout.preferredWidth: 400
                Layout.alignment: Qt.AlignTop
                Layout.fillHeight: true
                title: qsTr("Details")
                icon: Icons.info
                accent: Theme.cyan
                lobes: 7; hoverLobes: 11

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    Fact { icon: Icons.check; label: qsTr("Available"); value: page.b(page.m.available) }
                    Fact {
                        icon: Icons.chart
                        label: qsTr("Promised")
                        value: qsTr("%1 of %2 limit").arg(page.b(page.m.committed)).arg(page.b(page.m.commitLimit))
                    }
                    Fact { icon: Icons.disk; label: qsTr("Waiting to write"); value: page.b((page.m.dirty ?? 0) + (page.m.writeback ?? 0)) }
                    Fact { icon: Icons.folder; label: qsTr("Mapped files"); value: page.b(page.m.mapped) }
                    Fact {
                        icon: Icons.layers
                        label: qsTr("Kernel slab")
                        value: qsTr("%1 reclaimable, %2 not").arg(page.b(page.m.slabReclaimable)).arg(page.b(page.m.slabUnreclaimable))
                    }
                    Fact { icon: Icons.tree; label: qsTr("Page tables"); value: page.b(page.m.pageTables) }
                    Fact { visible: (page.m.anonHuge ?? 0) > 0; icon: Icons.memory; label: qsTr("Huge pages"); value: page.b(page.m.anonHuge) }
                    Fact {
                        visible: (page.m.zswap ?? 0) > 0
                        icon: Icons.swap
                        label: qsTr("Zswap")
                        value: qsTr("%1 squeezed into %2").arg(page.b(page.m.zswapped)).arg(page.b(page.m.zswap))
                    }
                    Fact { visible: (page.m.swapCached ?? 0) > 0; icon: Icons.swap; label: qsTr("Swap cache"); value: page.b(page.m.swapCached) }
                }
                Item { Layout.fillHeight: true }
            }
        }
    }
}
