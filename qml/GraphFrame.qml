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
    // Turns the scale's top value into a label; percentages by default.
    readonly property var percent: v => Math.round(v) + " %"
    property var formatScale: percent
    // Turns a value into text for the readout; more exact than the scale's label
    property var formatValue: formatScale === percent ? (v => v.toFixed(1) + " %") : formatScale
    // What the lines are, for the readout of a graph with two
    property string label: ""
    property string label2: ""

    spacing: 6
    Layout.fillWidth: true
    Layout.fillHeight: true
    Layout.minimumHeight: 80

    function clock(ms) {
        const d = new Date(ms)
        return d.toDateString() === new Date().toDateString() ? Qt.formatTime(d, "hh:mm:ss") : Qt.formatDateTime(d, "d MMM hh:mm:ss")
    }

    Item {
        visible: root.showLabels
        Layout.fillWidth: true
        implicitHeight: 14

        Text {
            anchors { left: parent.left; verticalCenter: parent.verticalCenter }
            visible: !graph.zoomed
            text: qsTr("Last %1").arg(SystemMonitor.formatDuration(root.span * SystemMonitor.interval / 1000 + 30))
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

    Item {
        Layout.fillWidth: true
        Layout.fillHeight: true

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
            zoomable: true
        }
    }
}
