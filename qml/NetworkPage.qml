import QtQuick
import QtQuick.Layouts
import Mittari

// One card per network interface: traffic over time, addresses and link facts.
Flickable {
    id: page
    contentHeight: col.implicitHeight + Theme.edge
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    flickDeceleration: 4000
    maximumFlickVelocity: 6000

    readonly property var emptyIface: ({ name: "", kind: "", up: false, physical: false, isDefault: false, mac: "", speed: -1,
                                         ipv4: [], ipv6: [], down: 0, upRate: 0, rxTotal: 0, txTotal: 0,
                                         rxPackets: 0, txPackets: 0, errors: 0, drops: 0, signal: 1 })
    function ifaceData(name) { return SystemMonitor.interfaces.find(x => x.name === name) ?? emptyIface }

    function iconFor(i) {
        return i.kind === "Wi-Fi" ? page.wifiIcon(i.signal)
             : i.kind === "VPN" ? Icons.vpn
             : i.kind === "Bridge" ? Icons.bridge
             : i.kind === "Virtual" ? Icons.virtualNet
             : i.kind === "USB Ethernet" ? Icons.usb : Icons.ethernet
    }
    function wifiIcon(dbm) {
        if (dbm > 0) return Icons.wifi
        return dbm >= -55 ? Icons.wifi4 : dbm >= -67 ? Icons.wifi3 : dbm >= -75 ? Icons.wifi2 : Icons.wifi1
    }
    function signalWord(dbm) {
        return dbm >= -55 ? qsTr("Excellent") : dbm >= -67 ? qsTr("Good") : dbm >= -75 ? qsTr("Fair") : qsTr("Weak")
    }
    function speedText(mbps) {
        return mbps >= 1000 ? (mbps / 1000) + " Gb/s" : mbps + " Mb/s"
    }
    function packets(v) { return v >= 10000 ? (v / 1000).toFixed(1) + " k/s" : Math.round(v) + " /s" }

    ColumnLayout {
        id: col
        width: page.width - Theme.edge
        spacing: Theme.pad

        Repeater {
            model: SystemMonitor.interfaceNames.filter(n => !Settings.hiddenInterfaces.includes(n)
                                                           && (Settings.showVirtualInterfaces || !SystemMonitor.virtualInterfaces.includes(n)))

            Card {
                id: card
                required property string modelData
                readonly property var i: page.ifaceData(modelData)
                Layout.fillWidth: true
                title: i.name + "  ·  " + i.kind
                subtitle: [i.up ? qsTr("Connected") : qsTr("Not connected"),
                           i.speed > 0 ? page.speedText(i.speed) : "",
                           i.isDefault ? qsTr("Default route") : ""].filter(s => s).join("  ·  ")
                icon: page.iconFor(i)
                accent: i.up ? Theme.cyan : Theme.textFaint
                lobes: 5; hoverLobes: 9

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
                            series: SystemMonitor.series("net:" + card.i.name + ":down")
                            series2: SystemMonitor.series("net:" + card.i.name + ":up")
                            span: SystemMonitor.rangeSamples
                            color: Theme.cyan
                            color2: Theme.purple
                            mirrored: true
                            minScale: 128 * 1024
                            binaryScale: true
                            formatScale: v => SystemMonitor.formatRate(v)
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            Legend { Layout.fillWidth: true; large: true; color: Theme.cyan; label: qsTr("Download"); value: SystemMonitor.formatRate(card.i.down) }
                            Legend { Layout.fillWidth: true; large: true; color: Theme.purple; label: qsTr("Upload"); value: SystemMonitor.formatRate(card.i.upRate) }
                        }
                        Flow {
                            Layout.fillWidth: true
                            spacing: 8
                            StatChip { icon: Icons.down; iconColor: Theme.cyan; label: qsTr("Received"); value: SystemMonitor.formatBytes(card.i.rxTotal) }
                            StatChip { icon: Icons.up; iconColor: Theme.purple; label: qsTr("Sent"); value: SystemMonitor.formatBytes(card.i.txTotal) }
                            StatChip { icon: Icons.packets; label: qsTr("Packets"); value: page.packets(card.i.rxPackets) + " in  ·  " + page.packets(card.i.txPackets) + " out" }
                            StatChip {
                                visible: card.i.errors > 0 || card.i.drops > 0
                                icon: Icons.alert
                                iconColor: Theme.red
                                label: qsTr("Errors")
                                value: qsTr("%1 errors · %2 dropped").arg(card.i.errors).arg(card.i.drops)
                                valueColor: Theme.red
                            }
                        }
                    }

                    ColumnLayout {
                        Layout.preferredWidth: 340
                        Layout.alignment: Qt.AlignTop
                        spacing: 10
                        SectionTitle { text: qsTr("CONNECTION") }
                        Fact {
                            visible: card.i.kind === "Wi-Fi" && card.i.signal <= 0
                            icon: page.wifiIcon(card.i.signal)
                            label: qsTr("Signal")
                            value: page.signalWord(card.i.signal) + "  ·  " + Math.round(card.i.signal) + " dBm"
                            labelWidth: 72
                        }
                        Fact { icon: Icons.ip; label: "IPv4"; value: card.i.ipv4.length ? card.i.ipv4.join("\n") : "–"; labelWidth: 72 }
                        Fact { visible: card.i.ipv6.length > 0; icon: Icons.ip; label: "IPv6"; value: card.i.ipv6.join("\n"); labelWidth: 72 }
                        Fact { visible: card.i.mac !== ""; icon: Icons.chip; label: qsTr("Hardware"); value: card.i.mac; labelWidth: 72 }
                        Fact { visible: card.i.speed > 0; icon: Icons.speed; label: qsTr("Link speed"); value: page.speedText(card.i.speed); labelWidth: 72 }
                    }
                }
            }
        }
    }
}
