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

    readonly property var emptyDisk: ({ name: "", model: "", kind: "", size: 0, removable: false, read: 0, write: 0,
                                        iops: 0, busy: 0, readTotal: 0, writeTotal: 0, temperature: -1, volumes: [] })
    function diskData(name) { return SystemMonitor.disks.find(x => x.name === name) ?? emptyDisk }

    function iconFor(kind) {
        return kind === "USB" || kind === "SD card" ? Icons.usbDrive : Icons.disk
    }

    ColumnLayout {
        id: col
        width: page.width - Theme.edge
        spacing: Theme.pad

        Repeater {
            model: SystemMonitor.diskNames.filter(n => !Settings.hiddenDisks.includes(n))

            Card {
                id: card
                required property string modelData
                readonly property var d: page.diskData(modelData)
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

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        spacing: 12
                        GraphFrame {
                            Layout.preferredHeight: 170
                            Layout.fillHeight: false
                            series: SystemMonitor.series("disk:" + card.d.name + ":read")
                            series2: SystemMonitor.series("disk:" + card.d.name + ":write")
                            span: SystemMonitor.rangeSamples
                            color: Theme.yellow
                            color2: Theme.orange
                            mirrored: true
                            minScale: 1024 * 1024
                            binaryScale: true
                            formatScale: v => SystemMonitor.formatRate(v)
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
            }
        }
    }
}
