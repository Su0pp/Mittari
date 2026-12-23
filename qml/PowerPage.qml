import QtQuick
import QtQuick.Layouts
import Mittari

// Batteries, the power profile, where the power goes, and wireless devices' batteries.
Flickable {
    id: page
    signal message(string text)

    contentHeight: col.implicitHeight + Theme.edge
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    flickDeceleration: 4000
    maximumFlickVelocity: 6000

    WheelScroll { flickable: page }

    readonly property var emptyBattery: ({ name: "", model: "", manufacturer: "", technology: "", status: "", percent: -1,
                                           energyNow: -1, energyFull: -1, energyDesign: -1, health: -1, power: -1,
                                           voltage: -1, cycles: -1, timeLeft: -1, thresholdStart: -1, thresholdEnd: -1 })
    function battery(name) { return SystemMonitor.batteries.find(b => b.name === name) ?? emptyBattery }

    function levelColor(p) { return p < 15 ? Theme.red : p < 30 ? Theme.yellow : Theme.green }
    function wh(v) { return v >= 0 ? v.toFixed(v < 10 ? 2 : 1) + " Wh" : "–" }
    function watts(v) { return v >= 0 ? v.toFixed(v < 10 ? 1 : 0) + " W" : "–" }
    function statusText(b) {
        const t = b.timeLeft > 0 ? SystemMonitor.formatDuration(b.timeLeft) : ""
        switch (b.status) {
        case "Charging": return t ? qsTr("Charging, full in %1").arg(t) : qsTr("Charging")
        case "Discharging": return t ? qsTr("On battery, %1 left").arg(t) : qsTr("On battery")
        case "Full": return qsTr("Fully charged")
        case "Not charging": return qsTr("Plugged in, not charging")
        }
        return b.status
    }
    function profileLabel(p) {
        return p === "power-saver" ? qsTr("Power saver") : p === "balanced" ? qsTr("Balanced")
             : p === "performance" ? qsTr("Performance") : p
    }
    function profileIcon(p) { return p === "power-saver" ? Icons.leaf : p === "performance" ? Icons.rocket : Icons.balance }
    function deviceIcon(b) {
        const s = (b.model + " " + b.name).toLowerCase()
        return s.includes("mouse") ? Icons.mouse : s.includes("keyboard") ? Icons.keyboard
             : s.includes("head") || s.includes("buds") || s.includes("audio") ? Icons.headphones
             : s.includes("controller") || s.includes("pad") || s.includes("ps-controller") ? Icons.gamepad : Icons.battery
    }

    // What uses power, as far as Mittari can tell
    readonly property var consumers: {
        const l = []
        if (SystemMonitor.cpuPower >= 0) l.push({ label: qsTr("Processor package"), icon: Icons.cpu, w: SystemMonitor.cpuPower, color: Theme.blue })
        for (const g of SystemMonitor.gpus)
            if ((g.power ?? -1) >= 0) l.push({ label: g.name, icon: Icons.gpu, w: g.power, color: Theme.green })
        for (const b of SystemMonitor.batteries)
            if (b.status === "Discharging" && b.power > 0) l.push({ label: qsTr("Whole computer (from battery)"), icon: Icons.battery, w: b.power, color: Theme.yellow })
        return l
    }
    readonly property real consumersMax: Math.max(1, ...consumers.map(c => c.w))

    ColumnLayout {
        id: col
        width: page.width - Theme.edge
        spacing: Theme.pad

        Card {
            visible: !SystemMonitor.hasPowerInfo
            Layout.fillWidth: true
            Layout.preferredHeight: 220
            title: qsTr("Nothing to show")
            subtitle: qsTr("No battery, no power profiles (power-profiles-daemon) and no readable power meters")
            icon: Icons.power
            accent: Theme.textFaint
        }

        // ---- One section per battery ----
        Repeater {
            model: SystemMonitor.batteryNames

            ColumnLayout {
                id: batRow
                required property string modelData
                readonly property var b: page.battery(modelData)
                Layout.fillWidth: true
                spacing: Theme.pad

              RowLayout {
                Layout.fillWidth: true
                spacing: Theme.pad

                Card {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    Layout.preferredHeight: 470
                    title: SystemMonitor.batteryNames.length > 1 ? qsTr("Battery %1").arg(batRow.b.name) : qsTr("Battery")
                    subtitle: page.statusText(batRow.b)
                    icon: batRow.b.status === "Charging" ? Icons.batteryCharging : batRow.b.percent < 15 ? Icons.batteryLow : Icons.battery
                    accent: page.levelColor(batRow.b.percent)
                    lobes: 6; hoverLobes: 10
                    value: batRow.b.percent >= 0 ? Math.round(batRow.b.percent) : ""
                    unit: "%"
                    caption: batRow.b.power > 0 ? (batRow.b.status === "Charging" ? "+" : "−") + page.watts(batRow.b.power) : ""

                    UsageBar {
                        Layout.fillWidth: true
                        implicitHeight: 22
                        gap: 5
                        segments: [{ value: Math.max(0, batRow.b.percent) / 100, color: page.levelColor(batRow.b.percent) }]
                    }
                    GraphFrame {
                        series: SystemMonitor.series("battery:" + batRow.b.name + ":percent")
                        span: SystemMonitor.rangeSamples
                        color: page.levelColor(batRow.b.percent)
                        maxValue: 100
                    }
                    SectionTitle { text: batRow.b.status === "Charging" ? qsTr("CHARGING RATE") : qsTr("POWER DRAW") }
                    GraphFrame {
                        Layout.preferredHeight: 90
                        Layout.fillHeight: false
                        series: SystemMonitor.series("battery:" + batRow.b.name + ":power")
                        span: SystemMonitor.rangeSamples
                        color: Theme.yellow
                        minScale: 10
                        formatScale: v => Math.round(v) + " W"
                        formatValue: v => v.toFixed(1) + " W"
                    }
                }

                Card {
                    Layout.preferredWidth: 380
                    Layout.alignment: Qt.AlignTop
                    Layout.preferredHeight: 470
                    title: qsTr("Health")
                    subtitle: [batRow.b.manufacturer, batRow.b.model].filter(s => s).join("  ")
                    icon: Icons.batteryHealth
                    accent: batRow.b.health < 0 ? Theme.cyan : batRow.b.health < 60 ? Theme.red : batRow.b.health < 80 ? Theme.yellow : Theme.green
                    lobes: 9; hoverLobes: 5
                    value: batRow.b.health >= 0 ? Math.round(batRow.b.health) : ""
                    unit: "%"
                    caption: batRow.b.health >= 0 ? qsTr("of its original capacity") : ""

                    UsageBar {
                        visible: batRow.b.health >= 0
                        Layout.fillWidth: true
                        implicitHeight: 10
                        gap: 3
                        segments: [{ value: Math.min(1, batRow.b.health / 100), color: Theme.green }]
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        Fact { icon: Icons.battery; label: qsTr("Holds now"); value: page.wh(batRow.b.energyFull) }
                        Fact { icon: Icons.batteryHealth; label: qsTr("When new"); value: page.wh(batRow.b.energyDesign) }
                        Fact { icon: Icons.power; label: qsTr("Charge now"); value: page.wh(batRow.b.energyNow) }
                        Fact { visible: batRow.b.cycles > 0; icon: Icons.history; label: qsTr("Charge cycles"); value: String(batRow.b.cycles) }
                        Fact {
                            visible: batRow.b.thresholdEnd > 0 && batRow.b.thresholdEnd < 100
                            icon: Icons.shield
                            label: qsTr("Charge limit")
                            value: batRow.b.thresholdStart > 0
                                   ? qsTr("Charges from %1 % up to %2 %").arg(batRow.b.thresholdStart).arg(batRow.b.thresholdEnd)
                                   : qsTr("Stops at %1 %").arg(batRow.b.thresholdEnd)
                        }
                        Fact { visible: batRow.b.voltage > 0; icon: Icons.pulse; label: qsTr("Voltage"); value: batRow.b.voltage.toFixed(2) + " V" }
                        Fact { visible: batRow.b.technology !== ""; icon: Icons.chip; label: qsTr("Chemistry"); value: batRow.b.technology }
                        Fact {
                            icon: Icons.plug
                            label: qsTr("Charger")
                            value: !SystemMonitor.hasAc ? qsTr("Not reported") : SystemMonitor.acOnline ? qsTr("Plugged in") : qsTr("Unplugged")
                        }
                    }
                    Item { Layout.fillHeight: true }
                }
              }

                // ---- Health over months ----
                Card {
                    id: aging
                    readonly property var history: SystemMonitor.history
                    // {days, span, since, health, cycles} of the first day recorded
                    property var start: ({})
                    property var healthSeries: null
                    function look() {
                        healthSeries = history.batteryHealth(batRow.modelData)
                        start = history.batteryStart(batRow.modelData)
                    }
                    readonly property real change: batRow.b.health - (start.health ?? batRow.b.health)
                    readonly property bool several: (start.days ?? 0) > 1
                    Component.onCompleted: look()
                    Connections { target: aging.history; function onBatteryLogged() { aging.look() } }

                    visible: batRow.b.health >= 0
                    Layout.fillWidth: true
                    title: qsTr("Health over time")
                    subtitle: !several ? qsTr("Recording since today")
                            : [qsTr("Since %1").arg(Qt.formatDate(new Date(start.since), "d MMM yyyy")),
                               start.cycles > 0 && batRow.b.cycles > start.cycles ? qsTr("%1 charge cycles").arg(batRow.b.cycles - start.cycles) : ""].filter(s => s).join("  ·  ")
                    icon: Icons.chart
                    accent: Theme.green
                    lobes: 5; hoverLobes: 8
                    value: several ? (change > 0.05 ? "+" : change < -0.05 ? "−" : "±") + Math.abs(change).toFixed(1) : ""
                    unit: "%"

                    GraphFrame {
                        visible: aging.several
                        Layout.preferredHeight: 150
                        Layout.fillHeight: false
                        series: aging.healthSeries
                        span: Math.max(30, aging.start.span ?? 30)
                        spanText: qsTr("Last %1 days").arg(span)
                        daily: true
                        joinGaps: true
                        fitRange: true
                        minScale: 8
                        color: Theme.green
                        formatScale: v => Math.round(v) + " %"
                        formatValue: v => v.toFixed(1) + " %"
                        label: qsTr("Health")
                    }
                    Text {
                        visible: !aging.several
                        Layout.fillWidth: true
                        text: aging.history.enabled ? qsTr("Mittari notes the battery's health once a day. After a few days a graph shows here how it ages.")
                                                    : qsTr("Turn on “Keep a history” in Settings to see how the battery ages.")
                        color: Theme.textMuted
                        wrapMode: Text.WordWrap
                        font { family: Theme.font; pixelSize: Theme.textSmall }
                    }
                }
            }
        }

        RowLayout {
            visible: SystemMonitor.powerProfiles.length > 0 || page.consumers.length > 0
            Layout.fillWidth: true
            spacing: Theme.pad

            // ---- Power profile ----
            Card {
                visible: SystemMonitor.powerProfiles.length > 0
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.alignment: Qt.AlignTop
                Layout.fillHeight: true
                title: qsTr("Power profile")
                subtitle: qsTr("Set through power-profiles-daemon, for the whole system")
                icon: page.profileIcon(SystemMonitor.powerProfile)
                accent: SystemMonitor.powerProfile === "power-saver" ? Theme.green : SystemMonitor.powerProfile === "performance" ? Theme.orange : Theme.blue
                lobes: 8; hoverLobes: 4

                Segmented {
                    Layout.alignment: Qt.AlignLeft
                    options: SystemMonitor.powerProfiles.map(p => ({ label: page.profileLabel(p), value: p }))
                    current: SystemMonitor.powerProfile
                    onPicked: v => {
                        const err = SystemMonitor.setPowerProfile(v)
                        page.message(err === "" ? qsTr("Power profile: %1").arg(page.profileLabel(v)) : err)
                    }
                }
                Text {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    text: SystemMonitor.powerProfile === "power-saver" ? qsTr("Slower and cooler; the battery lasts longest.")
                        : SystemMonitor.powerProfile === "performance" ? qsTr("Fastest; uses more power and runs warmer.")
                        : qsTr("A balance of speed and power use.")
                    color: Theme.textMuted
                    font { family: Theme.font; pixelSize: Theme.textSmall }
                }
                Item { Layout.fillHeight: true }
            }

            // ---- Where the power goes ----
            Card {
                visible: page.consumers.length > 0
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.alignment: Qt.AlignTop
                Layout.fillHeight: true
                title: qsTr("Where the power goes")
                subtitle: qsTr("What the hardware reports")
                icon: Icons.power
                accent: Theme.yellow
                lobes: 5; hoverLobes: 11

                GraphFrame {
                    visible: SystemMonitor.cpuPower >= 0
                    Layout.preferredHeight: 90
                    Layout.fillHeight: false
                    series: SystemMonitor.series("power:cpu")
                    span: SystemMonitor.rangeSamples
                    color: Theme.blue
                    minScale: 10
                    formatScale: v => Math.round(v) + " W"
                    formatValue: v => v.toFixed(1) + " W"
                }
                Repeater {
                    model: page.consumers.length
                    ColumnLayout {
                        readonly property var c: page.consumers[index] ?? ({ label: "", icon: "", w: 0, color: Theme.blue })
                        Layout.fillWidth: true
                        spacing: 6
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10
                            Icon { path: parent.parent.c.icon; size: 16; color: Theme.textMuted }
                            Text { Layout.fillWidth: true; text: parent.parent.c.label; color: Theme.textDim; elide: Text.ElideRight; font { family: Theme.font; pixelSize: Theme.textSmall } }
                            Text { text: page.watts(parent.parent.c.w); color: Theme.text; font { family: Theme.font; pixelSize: Theme.textSmall; weight: Font.Medium } }
                        }
                        UsageBar {
                            Layout.fillWidth: true
                            implicitHeight: 6
                            gap: 3
                            segments: [{ value: parent.c.w / page.consumersMax, color: parent.c.color }]
                        }
                    }
                }
                Item { Layout.fillHeight: true }
            }
        }

        // ---- Wireless devices ----
        Card {
            visible: SystemMonitor.deviceBatteries.length > 0
            Layout.fillWidth: true
            title: qsTr("Devices")
            subtitle: qsTr("Batteries of mice, keyboards, headsets and controllers")
            icon: Icons.mouse
            accent: Theme.purple
            lobes: 7; hoverLobes: 12

            Repeater {
                model: SystemMonitor.deviceBatteries.length
                RowLayout {
                    id: devRow
                    readonly property var b: SystemMonitor.deviceBatteries[index] ?? page.emptyBattery
                    Layout.fillWidth: true
                    spacing: 12
                    Icon { path: page.deviceIcon(devRow.b); size: 20; color: Theme.textMuted }
                    ColumnLayout {
                        Layout.preferredWidth: 260
                        spacing: 0
                        Text { Layout.fillWidth: true; text: devRow.b.model || devRow.b.name; color: Theme.text; elide: Text.ElideRight; font { family: Theme.font; pixelSize: Theme.textBody } }
                        Text { Layout.fillWidth: true; text: page.statusText(devRow.b); color: Theme.textMuted; font { family: Theme.font; pixelSize: Theme.textSmall } }
                    }
                    UsageBar {
                        Layout.fillWidth: true
                        implicitHeight: 10
                        gap: 3
                        segments: [{ value: Math.max(0, devRow.b.percent) / 100, color: page.levelColor(devRow.b.percent) }]
                    }
                    Text {
                        Layout.preferredWidth: 48
                        horizontalAlignment: Text.AlignRight
                        text: devRow.b.percent >= 0 ? Math.round(devRow.b.percent) + " %" : "–"
                        color: Theme.text
                        font { family: Theme.font; pixelSize: Theme.textBody; weight: Font.Medium }
                    }
                }
            }
        }
    }
}
