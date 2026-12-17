import QtQuick
import QtQuick.Layouts
import Mittari

// A live graph with faint guide lines, the time span on the left and the scale on the right.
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
    property var formatScale: function (v) { return Math.round(v) + " %" }

    spacing: 6
    Layout.fillWidth: true
    Layout.fillHeight: true
    Layout.minimumHeight: 80

    RowLayout {
        visible: root.showLabels
        Layout.fillWidth: true
        Text {
            Layout.fillWidth: true
            text: qsTr("Last %1").arg(SystemMonitor.formatDuration(root.span * SystemMonitor.interval / 1000 + 30))
            color: Theme.textFaint
            font { family: Theme.font; pixelSize: 11 }
        }
        Text {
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
    }
}
