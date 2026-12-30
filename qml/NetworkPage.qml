import QtQuick
import QtQuick.Layouts
import Mittari

// One card per network interface: traffic over time, addresses and link facts.
Flickable {
    id: page
    signal openProcess(int pid)
    // Programs whose connections are open in the list
    property var expanded: []
    function toggle(name) {
        const l = expanded.slice()
        const i = l.indexOf(name)
        if (i >= 0) l.splice(i, 1); else l.push(name)
        expanded = l
    }
    contentHeight: col.implicitHeight + Theme.edge
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    flickDeceleration: 4000
    maximumFlickVelocity: 6000

    WheelScroll { flickable: page }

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

        // ---- Programs ----
        Card {
            Layout.fillWidth: true
            title: qsTr("Programs using the network")
            subtitle: SystemMonitor.netAppsError !== "" ? SystemMonitor.netAppsError
                      : qsTr("TCP traffic is measured per program; UDP connections (like QUIC) are listed without rates")
            icon: Icons.web
            accent: Theme.cyan
            lobes: 7; hoverLobes: 4

            // Column titles
            RowLayout {
                visible: SystemMonitor.netApps.length > 0
                Layout.fillWidth: true
                Layout.leftMargin: 10
                Layout.rightMargin: 12
                spacing: 12
                Item { Layout.preferredWidth: 24 }
                Text { Layout.fillWidth: true; text: qsTr("Program"); color: Theme.textMuted; font { family: Theme.font; pixelSize: Theme.textSmall; weight: Font.Medium } }
                Text { Layout.preferredWidth: 96; horizontalAlignment: Text.AlignRight; text: qsTr("Download"); color: Theme.textMuted; font { family: Theme.font; pixelSize: Theme.textSmall; weight: Font.Medium } }
                Text { Layout.preferredWidth: 96; horizontalAlignment: Text.AlignRight; text: qsTr("Upload"); color: Theme.textMuted; font { family: Theme.font; pixelSize: Theme.textSmall; weight: Font.Medium } }
                Text { Layout.preferredWidth: 120; horizontalAlignment: Text.AlignRight; text: qsTr("Connections"); color: Theme.textMuted; font { family: Theme.font; pixelSize: Theme.textSmall; weight: Font.Medium } }
                Item { Layout.preferredWidth: 18 }
            }

            Repeater {
                model: SystemMonitor.netApps.length
                ColumnLayout {
                    id: app
                    readonly property var a: SystemMonitor.netApps[index] ?? ({ pid: 0, name: "", icon: "", down: 0, up: 0, tcp: 0, udp: 0, connections: [], more: 0 })
                    readonly property bool open: page.expanded.includes(a.name)
                    Layout.fillWidth: true
                    spacing: 0

                    Item {
                        Layout.fillWidth: true
                        implicitHeight: 44
                        Rectangle {
                            anchors.fill: parent
                            radius: app.open ? Theme.radiusLarge : Theme.radiusMedium
                            color: app.open ? Theme.surfaceHigh : Theme.text
                            opacity: app.open ? 1 : rowMa.pressed ? 0.1 : rowMa.containsMouse ? 0.05 : 0
                        }
                        RowLayout {
                            anchors { fill: parent; leftMargin: 10; rightMargin: 12 }
                            spacing: 12
                            AppIcon { size: 24; name: app.a.icon; label: app.a.name }
                            Text {
                                Layout.fillWidth: true
                                text: app.a.name
                                color: app.a.pid === 0 ? Theme.textDim : Theme.text
                                elide: Text.ElideRight
                                font { family: Theme.font; pixelSize: Theme.textBody }
                            }
                            Text {
                                Layout.preferredWidth: 96
                                horizontalAlignment: Text.AlignRight
                                text: app.a.down > 0 ? SystemMonitor.formatRate(app.a.down) : "–"
                                color: app.a.down > 0 ? Theme.cyan : Theme.textFaint
                                font { family: Theme.font; pixelSize: Theme.textSmall + 1; weight: Font.Medium }
                            }
                            Text {
                                Layout.preferredWidth: 96
                                horizontalAlignment: Text.AlignRight
                                text: app.a.up > 0 ? SystemMonitor.formatRate(app.a.up) : "–"
                                color: app.a.up > 0 ? Theme.purple : Theme.textFaint
                                font { family: Theme.font; pixelSize: Theme.textSmall + 1; weight: Font.Medium }
                            }
                            Text {
                                Layout.preferredWidth: 120
                                horizontalAlignment: Text.AlignRight
                                text: [app.a.tcp > 0 ? app.a.tcp + " TCP" : "", app.a.udp > 0 ? app.a.udp + " UDP" : ""].filter(x => x).join("  ·  ")
                                color: Theme.textMuted
                                font { family: Theme.font; pixelSize: Theme.textSmall }
                            }
                            Icon {
                                path: Icons.chevronRight
                                size: 18
                                rotation: app.open ? 90 : 0
                                color: Theme.textMuted
                                Behavior on rotation { NumberAnimation { duration: Theme.medium; easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.springFast } }
                            }
                        }
                        MouseArea {
                            id: rowMa
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: page.toggle(app.a.name)
                        }
                    }

                    // Its connections
                    ColumnLayout {
                        visible: app.open
                        Layout.fillWidth: true
                        Layout.leftMargin: 46
                        Layout.rightMargin: 42
                        Layout.topMargin: 6
                        Layout.bottomMargin: 10
                        spacing: 4
                        Repeater {
                            model: app.open ? app.a.connections.length : 0
                            RowLayout {
                                readonly property var c: app.a.connections[index] ?? ({ proto: "", remote: "", state: "", down: 0, up: 0 })
                                Layout.fillWidth: true
                                spacing: 12
                                Rectangle {
                                    implicitWidth: 38; implicitHeight: 18; radius: 9
                                    color: Theme.tint(parent.c.proto === "tcp" ? Theme.cyan : Theme.purple, 0.15)
                                    Text { anchors.centerIn: parent; text: parent.parent.c.proto.toUpperCase(); color: parent.parent.c.proto === "tcp" ? Theme.cyan : Theme.purple; font { family: Theme.font; pixelSize: 10; weight: Font.Bold } }
                                }
                                Text { Layout.fillWidth: true; text: parent.c.remote; color: Theme.textDim; elide: Text.ElideMiddle; font { family: Theme.mono; pixelSize: Theme.textSmall } }
                                Text { text: parent.c.state; color: Theme.textFaint; font { family: Theme.font; pixelSize: Theme.textSmall } }
                                Text {
                                    Layout.preferredWidth: 150
                                    horizontalAlignment: Text.AlignRight
                                    text: parent.c.proto === "tcp" ? "↓ " + SystemMonitor.formatRate(parent.c.down) + "   ↑ " + SystemMonitor.formatRate(parent.c.up) : ""
                                    color: Theme.textMuted
                                    font { family: Theme.font; pixelSize: Theme.textSmall }
                                }
                            }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.topMargin: 4
                            Text {
                                Layout.fillWidth: true
                                visible: app.a.more > 0
                                text: qsTr("…and %1 more").arg(app.a.more)
                                color: Theme.textFaint
                                font { family: Theme.font; pixelSize: Theme.textSmall }
                            }
                            Item { Layout.fillWidth: true; visible: app.a.more <= 0 }
                            Button {
                                visible: app.a.pid > 0
                                kind: "text"
                                icon: Icons.processes
                                text: qsTr("Show in Processes")
                                onClicked: page.openProcess(app.a.pid)
                            }
                        }
                    }
                }
            }
            Text {
                visible: SystemMonitor.netApps.length === 0
                Layout.fillWidth: true
                text: qsTr("No programs have connections open right now.")
                color: Theme.textMuted
                font { family: Theme.font; pixelSize: Theme.textSmall }
            }
        }

        Repeater {
            model: SystemMonitor.interfaceNames.filter(n => !Settings.hiddenInterfaces.includes(n)
                                                           && (Settings.showVirtualInterfaces || !SystemMonitor.virtualInterfaces.includes(n)))

            Card {
                id: card
                required property string modelData
                cardKey: modelData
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
                        Layout.preferredWidth: 480 // a set share: see DisksPage
                        Layout.alignment: Qt.AlignTop
                        spacing: 12
                        GraphFrame {
                            Layout.preferredHeight: 170
                            Layout.fillHeight: false
                            series: SystemMonitor.series("net:" + card.i.name + ":down")
                            series2: SystemMonitor.series("net:" + card.i.name + ":up")
                            usage: ["net:down", "net:up"]
                            span: SystemMonitor.rangeSamples
                            color: Theme.cyan
                            color2: Theme.purple
                            mirrored: true
                            minScale: 128 * 1024
                            binaryScale: true
                            formatScale: v => SystemMonitor.formatRate(v)
                            label: qsTr("Download"); label2: qsTr("Upload")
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
