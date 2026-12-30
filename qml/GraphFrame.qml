import QtQuick
import QtQuick.Layouts
import Mittari

// A live graph with faint guide lines, the time span on the left and the scale on the right.
// Hovering shows the exact value and time; dragging sideways zooms in on that stretch.
ColumnLayout {
    id: root
    property alias series: graph.series
    property alias series2: graph.series2
    property alias color: graph.color
    property alias color2: graph.color2
    property alias mirrored: graph.mirrored
    property alias maxValue: graph.maxValue
    property alias minScale: graph.minScale
    property alias binaryScale: graph.binaryScale
    // Samples shown; the label says how long that is
    property alias span: graph.span
    property bool showLabels: true
    // What the span is, in words, when it isn't live samples or long-term minutes
    property string spanText: ""
    property alias fitRange: graph.fitRange
    property alias joinGaps: graph.joinGaps
    property bool daily: false
    readonly property bool longView: graph.span < 0
    // Turns the scale's top value into a label; percentages by default.
    readonly property var percent: v => Math.round(v) + " %"
    property var formatScale: percent
    // Turns a value into text for the readout; more exact than the scale's label
    property var formatValue: formatScale === percent ? (v => v.toFixed(1) + " %") : formatScale
    // What the lines are, for the readout of a graph with two
    property string label: ""
    property string label2: ""
    // Which programs' use of what a click asks for: one kind (see AppUsage) per line
    property var usage: []

    spacing: 6
    Layout.fillWidth: true
    Layout.fillHeight: true
    Layout.minimumHeight: 80

    function clock(ms) {
        const d = new Date(ms)
        if (daily) return Qt.formatDate(d, "d MMM yyyy")
        if (longView) return Qt.formatDateTime(d, "ddd hh:mm")
        return d.toDateString() === new Date().toDateString() ? Qt.formatTime(d, "hh:mm:ss") : Qt.formatDateTime(d, "d MMM hh:mm:ss")
    }

    Item {
        visible: root.showLabels
        Layout.fillWidth: true
        implicitHeight: 14

        Text {
            anchors { left: parent.left; verticalCenter: parent.verticalCenter }
            visible: !graph.zoomed
            text: root.spanText !== "" ? root.spanText : root.longView ? (root.span <= -10080 ? qsTr("Last 7 days") : qsTr("Last 24 h"))
                  : qsTr("Last %1").arg(SystemMonitor.formatDuration(root.span * SystemMonitor.interval / 1000 + 30))
            color: Theme.textFaint
            font { family: Theme.font; pixelSize: 11 }
        }
        // Zoomed in: which stretch, and the way back
        Rectangle {
            anchors { left: parent.left; verticalCenter: parent.verticalCenter }
            visible: graph.zoomed
            width: zoomRow.implicitWidth + 18
            height: 22
            radius: 11
            color: Theme.tint(graph.color, back.containsMouse ? 0.28 : 0.18)
            Row {
                id: zoomRow
                anchors.centerIn: parent
                spacing: 6
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: graph.zoomed ? root.clock(graph.zoomFrom) + " – " + root.clock(graph.zoomTill) : ""
                    color: Theme.text
                    font { family: Theme.font; pixelSize: 11; weight: Font.Medium }
                }
                Icon { anchors.verticalCenter: parent.verticalCenter; path: Icons.close; size: 13; color: Theme.textDim }
            }
            MouseArea {
                id: back
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: graph.resetZoom()
            }
            Tooltip { text: qsTr("Back to live (or double-click the graph)"); shown: back.containsMouse }
        }
        Text {
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            text: (root.mirrored ? "± " : "") + root.formatScale(graph.scaleMax)
            color: Theme.textFaint
            font { family: Theme.font; pixelSize: 11 }
        }
    }

    // Where hours and days begin, for the long views: [{x: 0..1, text, strong}]
    property var marks: []
    function placeMarks() {
        if (!longView) { if (marks.length > 0) marks = []; return }
        const till = graph.zoomed ? graph.zoomTill : SystemMonitor.history.lastMinute
        const from = graph.zoomed ? graph.zoomFrom : till + graph.span * 60000
        const most = Math.max(2, Math.floor(graph.width / 80)), min = 60000, hour = 3600000
        const step = [5 * min, 15 * min, 30 * min, hour, 3 * hour, 6 * hour, 12 * hour, 24 * hour].find(s => (till - from) / s <= most) ?? 48 * hour
        const out = []
        const t = new Date(from)
        t.setHours(0, 0, 0, 0)
        // Setting the hour and minute, not adding, keeps to the clock when summer time starts or ends
        for (let day = 0; day < 9; ++day)
            for (let ms = 0; ms < 24 * hour; ms += step) {
                const m = new Date(t.getFullYear(), t.getMonth(), t.getDate() + day, 0, ms / min)
                if (m.getTime() <= from || m.getTime() >= till) continue
                out.push({ x: (m.getTime() - from) / (till - from), midnight: ms === 0, text: ms === 0 ? Qt.formatDate(m, "ddd d") : Qt.formatTime(m, "hh:mm") })
            }
        marks = out
    }
    onLongViewChanged: placeMarks()
    Connections {
        target: graph
        function onViewUpdated() { root.placeMarks() }
        function onWidthChanged() { root.placeMarks() }
    }
    Component.onCompleted: placeMarks()

    Item {
        Layout.fillWidth: true
        Layout.fillHeight: true

        Repeater {
            model: root.marks
            Rectangle {
                x: Math.round(modelData.x * (parent.width - 4))
                width: 1
                height: parent.height
                color: modelData.midnight ? Theme.outline : Theme.outlineDim
                opacity: 0.7
            }
        }

        // Guide lines: quarters, or just the zero line when mirrored
        Repeater {
            model: root.mirrored ? [0.5] : [0, 0.25, 0.5, 0.75, 1]
            Rectangle {
                width: parent.width
                height: 1
                y: Math.round(modelData * (parent.height - 1))
                color: root.mirrored ? Theme.outline : Theme.outlineDim
                opacity: modelData === 1 && !root.mirrored ? 1 : 0.7
            }
        }

        Graph {
            id: graph
            anchors.fill: parent
        }
        GraphHover {
            target: graph
            format: root.formatValue
            label: root.label
            label2: root.label2
            zoomable: !root.daily
            daily: root.daily
            usage: root.usage
        }
        Text {
            anchors { right: parent.right; bottom: parent.bottom; bottomMargin: 2 }
            visible: root.fitRange
            text: root.formatScale(graph.scaleMin)
            color: Theme.textFaint
            font { family: Theme.font; pixelSize: 11 }
        }
    }

    Item {
        id: markRow
        visible: root.longView
        Layout.fillWidth: true
        implicitHeight: 14
        Repeater {
            model: root.marks
            Text {
                readonly property real middle: modelData.x * (markRow.width - 4)
                x: middle - width / 2
                visible: x >= 0 && x + width <= markRow.width
                text: modelData.text
                color: modelData.midnight ? Theme.textMuted : Theme.textFaint
                font { family: Theme.font; pixelSize: 11 }
            }
        }
    }
}
