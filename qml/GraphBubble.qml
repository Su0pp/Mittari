import QtQuick
import Mittari

// The graph readout: time and value(s) at the pointer. Placed once, over the whole window.
Rectangle {
    id: root
    readonly property bool shown: GraphTip.owner !== null && GraphTip.owner.visible

    width: col.implicitWidth + 24
    height: col.implicitHeight + 16
    radius: Theme.radiusMedium
    color: Theme.surfaceHighest
    border.color: Theme.outline
    border.width: 1
    z: 900
    // Above the point, or below it near the top of the window
    x: Math.round(Math.max(8, Math.min(parent.width - width - 8, GraphTip.px - width / 2)))
    y: Math.round(GraphTip.py - height - 14 < 8 ? GraphTip.py + 18 : GraphTip.py - height - 14)
    visible: opacity > 0
    opacity: shown ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: Theme.fast } }

    Column {
        id: col
        anchors.centerIn: parent
        spacing: 4
        Text {
            text: GraphTip.time
            color: Theme.textMuted
            font { family: Theme.font; pixelSize: 11 }
        }
        Repeater {
            model: GraphTip.rows.length
            Row {
                id: line
                readonly property var r: GraphTip.rows[index] ?? ({ color: "transparent", label: "", value: "" })
                spacing: 7
                Rectangle { anchors.verticalCenter: parent.verticalCenter; width: 8; height: 8; radius: 4; color: line.r.color }
                Text {
                    visible: line.r.label !== ""
                    text: line.r.label
                    color: Theme.textDim
                    font { family: Theme.font; pixelSize: Theme.textSmall }
                }
                Text {
                    text: line.r.value
                    color: Theme.text
                    font { family: Theme.font; pixelSize: Theme.textSmall + 1; weight: Font.Medium }
                }
            }
        }
        Text {
            visible: GraphTip.hint !== ""
            text: GraphTip.hint
            color: Theme.textFaint
            font { family: Theme.font; pixelSize: 11 }
        }
    }
}
