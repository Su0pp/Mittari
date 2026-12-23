import QtQuick
import QtQuick.Layouts
import Mittari

// Every hardware sensor, one card per chip, each reading with a small graph.
Flickable {
    id: page
    contentHeight: col.implicitHeight + Theme.edge
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    flickDeceleration: 4000
    maximumFlickVelocity: 6000

    WheelScroll { flickable: page }

    property var columns: []
    function split() {
        const n = width > 1100 ? 2 : 1
        const cols = [], weight = []
        for (let i = 0; i < n; ++i) { cols.push([]); weight.push(0) }
        for (const id of SystemMonitor.sensorNames) {
            const c = chipData(id)
            let best = 0
            for (let i = 1; i < n; ++i) if (weight[i] < weight[best]) best = i
            cols[best].push(id)
            weight[best] += 3 + c.readings.length // header counts as a few rows
        }
        columns = cols
    }
    onWidthChanged: Qt.callLater(split)
    Component.onCompleted: split()
    Connections { target: SystemMonitor; function onNamesChanged() { page.split() } }

    readonly property var emptyChip: ({ id: "", title: "", detail: "", readings: [] })
    function chipData(id) { return SystemMonitor.sensors.find(c => c.id === id) ?? emptyChip }

    function iconFor(title) {
        return title === "Processor" ? Icons.cpu
             : title.endsWith("graphics") ? Icons.gpu
             : title === "Memory module" ? Icons.memory
             : title === "NVMe drive" || title === "Drive" ? Icons.disk
             : title === "Motherboard" || title === "Chipset" ? Icons.chip
             : title === "Wi-Fi card" ? Icons.wifi
             : title === "Network card" ? Icons.ethernet
             : title === "Battery" || title === "Power supply" ? Icons.flash
             : Icons.thermometer
    }
    function kindIcon(k) {
        return k === "temp" ? Icons.thermometer : k === "fan" || k === "fanPercent" ? Icons.fan
             : k === "power" ? Icons.flash : Icons.pulse
    }
    // False when the sensor is there but has nothing to measure
    function measured(r) { return r.ok !== false }
    function format(r) {
        if (!measured(r)) return qsTr("N/A")
        switch (r.kind) {
        case "temp": return Theme.temp(r.value)
        case "fan": return Math.round(r.value) + " RPM"
        case "fanPercent": return Math.round(r.value) + " %"
        case "voltage": return r.value.toFixed(r.value < 10 ? 3 : 2) + " V"
        case "power": return r.value.toFixed(r.value < 100 ? 1 : 0) + " W"
        case "current": return r.value.toFixed(2) + " A"
        }
        return r.value.toFixed(1)
    }
    function accent(r) {
        return r.kind === "temp" ? Theme.tempColor(r.value)
             : r.kind === "fan" || r.kind === "fanPercent" ? Theme.cyan
             : r.kind === "power" ? Theme.yellow : Theme.purple
    }
    // Smallest span a sparkline zooms to, so steady readings stay flat instead of noisy
    function minSpan(k) {
        return k === "temp" ? 4 : k === "fan" ? 200 : k === "fanPercent" ? 10 : k === "power" ? 5 : k === "voltage" ? 0.05 : 0.5
    }

    ColumnLayout {
        id: col
        width: page.width - Theme.edge
        spacing: Theme.pad

        Card {
            visible: SystemMonitor.sensorNames.length === 0
            Layout.fillWidth: true
            Layout.preferredHeight: 220
            title: qsTr("No sensors found")
            subtitle: qsTr("Motherboard sensors may need a driver such as nct6775 or it87 (try sensors-detect from lm_sensors)")
            icon: Icons.thermometer
            accent: Theme.textFaint
        }

        // Two balanced columns (by number of readings) so cards of different heights pack tightly.
        // Recomputed only when chips come or go, so cards aren't rebuilt every sample.
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.pad

            Repeater {
                model: page.columns.length
                ColumnLayout {
                    id: column
                    readonly property var names: page.columns[index] ?? []
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.alignment: Qt.AlignTop
                    spacing: Theme.pad

            Repeater {
                model: column.names

                Card {
                    id: card
                    required property string modelData
                    cardKey: modelData
                    required property int index
                    readonly property var chip: page.chipData(modelData)
                    readonly property real hottest: {
                        let t = -1
                        for (const r of chip.readings) if (r.kind === "temp" && page.measured(r)) t = Math.max(t, r.value)
                        return t
                    }
                    Layout.fillWidth: true
                    title: chip.title
                    subtitle: chip.detail
                    icon: page.iconFor(chip.title)
                    accent: hottest >= 0 ? Theme.tempColor(hottest) : Theme.cyan
                    lobes: 4 + (index % 6); hoverLobes: 9
                    value: hottest >= 0 ? Theme.tempValue(hottest) : ""
                    unit: Theme.tempUnit

                    Repeater {
                        model: card.chip.readings.length
                        RowLayout {
                            id: rrow
                            readonly property var r: card.chip.readings[index] ?? ({ key: "", kind: "", label: "", value: 0, crit: -1 })
                            Layout.fillWidth: true
                            spacing: 10
                            Icon { path: page.kindIcon(rrow.r.kind); size: 16; color: Theme.textMuted }
                            Text {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 80
                                text: rrow.r.label.charAt(0).toUpperCase() + rrow.r.label.slice(1)
                                color: Theme.textDim
                                elide: Text.ElideRight
                                font { family: Theme.font; pixelSize: Theme.textSmall + 1 }
                            }
                            Graph {
                                id: spark
                                opacity: page.measured(rrow.r) ? 1 : 0
                                Layout.preferredWidth: 140
                                Layout.preferredHeight: 26
                                series: SystemMonitor.series("sensor:" + rrow.r.key)
                                span: SystemMonitor.rangeSamples
                                color: page.accent(rrow.r)
                                fitRange: true
                                minScale: page.minSpan(rrow.r.kind)
                                lineWidth: 1.6
                                fillOpacity: 0.22
                                GraphHover { target: spark; enabled: spark.opacity > 0; format: v => page.format(Object.assign({}, rrow.r, { value: v })) }
                            }
                            Text {
                                Layout.preferredWidth: 78
                                horizontalAlignment: Text.AlignRight
                                text: page.format(rrow.r)
                                color: !page.measured(rrow.r) ? Theme.textFaint : rrow.r.kind === "temp" ? Theme.tempColor(rrow.r.value) : Theme.text
                                font { family: Theme.font; pixelSize: Theme.textSmall + 1; weight: Font.Medium }
                            }
                        }
                    }
                }
            }
                }
            }
        }
    }
}
