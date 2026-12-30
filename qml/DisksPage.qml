import QtQuick
import QtQuick.Layouts
import Mittari

// One card per drive: read/write over time, how busy it is, and its volumes.
Flickable {
    id: page
    contentHeight: col.implicitHeight + Theme.edge
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    flickDeceleration: 4000
    maximumFlickVelocity: 6000

    WheelScroll { flickable: page }

    readonly property var emptyDisk: ({ name: "", model: "", kind: "", size: 0, removable: false, read: 0, write: 0,
                                        iops: 0, busy: 0, readTotal: 0, writeTotal: 0, temperature: -1, volumes: [] })
    function diskData(name) { return SystemMonitor.disks.find(x => x.name === name) ?? emptyDisk }

    function healthColor(h) {
        return !h ? Theme.textMuted : h.status === "failing" ? Theme.red : h.status === "warning" ? Theme.yellow : Theme.green
    }
    function healthText(h) {
        return !h ? "" : h.status === "failing" ? qsTr("Failing: back it up now")
             : h.status === "warning" ? qsTr("Keep an eye on it") : qsTr("Healthy")
    }

    function iconFor(kind) {
        return kind === "USB" || kind === "SD card" ? Icons.usbDrive : Icons.disk
    }

    ColumnLayout {
        id: col
        width: page.width - Theme.edge
        spacing: Theme.pad

        RowLayout {
            visible: SystemMonitor.healthNote !== ""
            Layout.fillWidth: true
            spacing: 8
            Icon { path: Icons.info; size: 16; color: Theme.textMuted }
            Text {
                Layout.fillWidth: true
                text: SystemMonitor.healthNote
                color: Theme.textMuted
                wrapMode: Text.WordWrap
                font { family: Theme.font; pixelSize: Theme.textSmall }
            }
        }

        Repeater {
            model: SystemMonitor.diskNames.filter(n => !Settings.hiddenDisks.includes(n))

            Card {
                id: card
                required property string modelData
                cardKey: modelData
                readonly property var d: page.diskData(modelData)
                readonly property var h: SystemMonitor.diskHealth[modelData] ?? null
                Layout.fillWidth: true
                title: d.model
                subtitle: [d.name, d.kind, SystemMonitor.formatBytes(d.size, 0)].join("  ·  ")
                icon: page.iconFor(d.kind)
                accent: Theme.yellow
                lobes: 12; hoverLobes: 7
                value: Math.round(d.busy)
                unit: "%"
                caption: qsTr("busy")

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.edge

                    // Both columns get a set share of the width. Without one, this column's natural
                    // width would come from the wrapping chips below, whose natural width comes
                    // from the column: Qt then gives up with "Polish loop detected".
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 480
                        Layout.alignment: Qt.AlignTop
                        spacing: 12
                        GraphFrame {
                            Layout.preferredHeight: 170
                            Layout.fillHeight: false
                            series: SystemMonitor.series("disk:" + card.d.name + ":read")
                            series2: SystemMonitor.series("disk:" + card.d.name + ":write")
                            usage: ["disk:read", "disk:write"]
                            span: SystemMonitor.rangeSamples
                            color: Theme.yellow
                            color2: Theme.orange
                            mirrored: true
                            minScale: 1024 * 1024
                            binaryScale: true
                            formatScale: v => SystemMonitor.formatRate(v)
                            label: qsTr("Read"); label2: qsTr("Write")
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            Legend { Layout.fillWidth: true; large: true; color: Theme.yellow; label: qsTr("Read"); value: SystemMonitor.formatRate(card.d.read) }
                            Legend { Layout.fillWidth: true; large: true; color: Theme.orange; label: qsTr("Write"); value: SystemMonitor.formatRate(card.d.write) }
                        }
                        Flow {
                            Layout.fillWidth: true
                            spacing: 8
                            StatChip { icon: Icons.pulse; label: qsTr("Operations"); value: Math.round(card.d.iops) + " /s" }
                            StatChip { icon: Icons.read; label: qsTr("Read since boot"); value: SystemMonitor.formatBytes(card.d.readTotal) }
                            StatChip { icon: Icons.write; label: qsTr("Written since boot"); value: SystemMonitor.formatBytes(card.d.writeTotal) }
                            StatChip {
                                visible: card.d.temperature >= 0
                                icon: Icons.thermometer
                                iconColor: Theme.tempColor(card.d.temperature)
                                value: Theme.temp(card.d.temperature)
                                valueColor: Theme.tempColor(card.d.temperature)
                            }
                            StatChip { visible: card.d.removable; icon: Icons.usb; value: qsTr("Removable") }
                        }
                    }

                    // Volumes
                    ColumnLayout {
                        Layout.preferredWidth: 340
                        Layout.alignment: Qt.AlignTop
                        spacing: 12
                        SectionTitle { text: qsTr("VOLUMES") }
                        Repeater {
                            model: card.d.volumes.length
                            ColumnLayout {
                                id: vol
                                Layout.fillWidth: true
                                spacing: 6
                                readonly property var v: card.d.volumes[index] ?? ({ mount: "", fs: "", device: "", used: 0, total: 0 })
                                readonly property real frac: v.total > 0 ? v.used / v.total : 0
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8
                                    Text {
                                        Layout.fillWidth: true
                                        text: vol.v.mount
                                        color: Theme.text
                                        elide: Text.ElideMiddle
                                        font { family: Theme.font; pixelSize: Theme.textBody; weight: Font.Medium }
                                    }
                                    Rectangle {
                                        implicitWidth: fsText.implicitWidth + 14; implicitHeight: 20; radius: 10
                                        color: Theme.tint(Theme.yellow, 0.14)
                                        Text { id: fsText; anchors.centerIn: parent; text: vol.v.fs; color: Theme.yellow; font { family: Theme.font; pixelSize: 11; weight: Font.Medium } }
                                    }
                                }
                                UsageBar {
                                    Layout.fillWidth: true
                                    implicitHeight: 10
                                    gap: 3
                                    segments: [{ value: parent.frac, color: parent.frac > 0.9 ? Theme.red : Theme.yellow }]
                                }
                                Text {
                                    text: qsTr("%1 free of %2  ·  %3").arg(SystemMonitor.formatBytes(vol.v.total - vol.v.used))
                                          .arg(SystemMonitor.formatBytes(vol.v.total, 0)).arg(vol.v.device)
                                    color: Theme.textMuted
                                    font { family: Theme.font; pixelSize: Theme.textSmall }
                                }
                            }
                        }
                        Text {
                            visible: card.d.volumes.length === 0
                            text: qsTr("Nothing mounted from this drive")
                            color: Theme.textMuted
                            font { family: Theme.font; pixelSize: Theme.textSmall }
                        }
                    }
                }

                // ---- Health (SMART, through udisks2) ----
                Rectangle {
                    visible: card.h !== null
                    Layout.fillWidth: true
                    Layout.topMargin: 4
                    height: 1
                    color: Theme.outlineDim
                }
                RowLayout {
                    visible: card.h !== null
                    Layout.fillWidth: true
                    spacing: Theme.edge

                    // Status pill
                    Rectangle {
                        Layout.alignment: Qt.AlignTop
                        readonly property color c: page.healthColor(card.h)
                        implicitWidth: statusRow.implicitWidth + 28
                        implicitHeight: 40
                        radius: 20
                        color: Theme.tint(c, 0.16)
                        Row {
                            id: statusRow
                            anchors.centerIn: parent
                            spacing: 8
                            Icon { anchors.verticalCenter: parent.verticalCenter; path: card.h && card.h.status === "good" ? Icons.shield : Icons.warning; size: 18; color: parent.parent.c }
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: page.healthText(card.h)
                                color: parent.parent.c
                                font { family: Theme.font; pixelSize: Theme.textBody; weight: Font.Medium }
                            }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        // Life used
                        RowLayout {
                            visible: card.h && card.h.lifeUsed >= 0
                            Layout.fillWidth: true
                            spacing: 10
                            Text { text: qsTr("Life used"); color: Theme.textMuted; font { family: Theme.font; pixelSize: Theme.textSmall } }
                            UsageBar {
                                Layout.fillWidth: true
                                implicitHeight: 8
                                gap: 3
                                segments: [{ value: card.h ? Math.min(1, card.h.lifeUsed / 100) : 0,
                                             color: card.h && card.h.lifeUsed >= 90 ? Theme.red : card.h && card.h.lifeUsed >= 70 ? Theme.yellow : Theme.green }]
                            }
                            Text {
                                text: card.h ? Math.round(card.h.lifeUsed) + " %" : ""
                                color: Theme.text
                                font { family: Theme.font; pixelSize: Theme.textSmall; weight: Font.Medium }
                            }
                        }
                        Flow {
                            Layout.fillWidth: true
                            spacing: 8
                            StatChip {
                                visible: card.h && card.h.powerOnHours >= 0
                                icon: Icons.clock
                                label: qsTr("Powered on")
                                value: card.h ? SystemMonitor.formatDuration(card.h.powerOnHours * 3600) : ""
                            }
                            StatChip {
                                visible: card.h && (card.h.dataWritten ?? -1) >= 0
                                icon: Icons.write
                                label: qsTr("Written in its life")
                                value: card.h ? SystemMonitor.formatBytes(card.h.dataWritten ?? 0) : ""
                            }
                            StatChip {
                                visible: card.h && (card.h.powerCycles ?? -1) >= 0
                                icon: Icons.power
                                label: qsTr("Power cycles")
                                value: card.h ? String(card.h.powerCycles) : ""
                            }
                            StatChip {
                                visible: card.h && (card.h.unsafeShutdowns ?? -1) > 0
                                icon: Icons.alert
                                label: qsTr("Unsafe shutdowns")
                                value: card.h ? String(card.h.unsafeShutdowns) : ""
                            }
                            StatChip {
                                visible: card.h && (card.h.spare ?? -1) >= 0
                                icon: Icons.layers
                                label: qsTr("Spare")
                                value: card.h ? Math.round(card.h.spare) + " %" : ""
                            }
                        }
                        // What's wrong, in words
                        Repeater {
                            model: card.h ? card.h.problems.length : 0
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Rectangle { width: 6; height: 6; radius: 3; color: page.healthColor(card.h) }
                                Text {
                                    Layout.fillWidth: true
                                    text: card.h ? card.h.problems[index] ?? "" : ""
                                    color: Theme.textDim
                                    wrapMode: Text.WordWrap
                                    font { family: Theme.font; pixelSize: Theme.textSmall }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
