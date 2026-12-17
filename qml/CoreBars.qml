import QtQuick

// One rounded column per logical CPU, filled from the bottom.
// On Intel hybrid CPUs the efficient cores are purple, the performance cores blue.
Item {
    id: root
    property var usages: []
    property var kinds: []
    implicitHeight: 56

    readonly property int n: usages.length
    readonly property real spacing: n > 24 ? 3 : n > 12 ? 4 : 6
    readonly property real barW: n ? Math.min(36, (width - spacing * (n - 1)) / n) : 0

    Repeater {
        model: root.n
        Item {
            id: bar
            readonly property real u: root.usages[index] ?? 0
            readonly property string kind: root.kinds[index] ?? ""
            x: index * (root.barW + root.spacing)
            width: root.barW
            height: root.height

            Rectangle {
                anchors.fill: parent
                radius: Math.min(width / 2, 8)
                color: Theme.surfaceHighest
            }
            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                radius: Math.min(width / 2, 8)
                height: Math.max(6, parent.height * bar.u / 100)
                color: bar.kind === "E" ? Theme.purple : Theme.blue
                opacity: 0.35 + 0.65 * Math.min(1, bar.u / 40)
            }
            HoverHandler { id: hh }
            Tooltip {
                shown: hh.hovered
                text: qsTr("CPU %1%2 · %3 %").arg(index)
                    .arg(bar.kind === "P" ? qsTr(" · Performance core") : bar.kind === "E" ? qsTr(" · Efficient core") : "")
                    .arg(Math.round(bar.u))
            }
        }
    }
}
