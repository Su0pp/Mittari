import QtQuick
import Mittari

// Goes over a Graph: shows the time and value under the pointer, and with `zoomable`,
// dragging across a stretch zooms in on it and double-clicking zooms back out. With `usage`,
// a click tells which programs were behind it.
Item {
    id: root
    required property Graph target
    property var format: v => v.toFixed(1)
    property string label: ""
    property string label2: ""
    property bool zoomable: false
    // A value per day rather than a moment
    property bool daily: false
    // Clicking asks which programs used most: a kind (see AppUsage) for each line
    property var usage: []
    readonly property bool asking: GraphUsage.owner === root // the answer is showing

    anchors.fill: target

    property var point: null
    readonly property bool hovering: hover.hovered && !drag.selecting

    function timeText(ms) {
        const d = new Date(ms)
        if (daily) return Qt.formatDate(d, "d MMM yyyy")
        if (target.span < 0) return Qt.formatDateTime(d, "ddd d MMM, hh:mm") // a value per minute
        return d.toDateString() === new Date().toDateString() ? Qt.formatTime(d, "hh:mm:ss") : Qt.formatDateTime(d, "d MMM hh:mm:ss")
    }
    // Which programs were behind the point at x
    function ask(x) {
        const p = target.pointAt(x)
        if (!p || p.time === undefined || isNaN(p.value)) return
        point = p
        GraphTip.hide(root)
        const at = root.mapToItem(null, p.x, Math.min(p.y, p.y2 ?? p.y))
        GraphUsage.show(root, at.x, at.y, p.time, usage.map((kind, i) => ({
            kind: kind, label: i === 0 ? root.label : root.label2, color: i === 0 ? target.color : target.color2 })))
    }
    onAskingChanged: refresh()
    function refresh() {
        if (asking) return // the crosshair stays on the point asked about
        const p = hovering && visible ? target.pointAt(hover.point.position.x) : null
        if (!p || p.x === undefined) {
            point = null
            GraphTip.hide(root)
            return
        }
        point = p
        if (isNaN(p.value)) {
            GraphTip.show(root, root.mapToItem(null, p.x, 0).x, root.mapToItem(null, 0, root.height / 2).y, timeText(p.time),
                          [{ color: Theme.textFaint, label: "", value: qsTr("Not recorded") }])
            return
        }
        const rows = [{ color: target.color, label: root.label, value: root.format(p.value) }]
        if (p.value2 !== undefined && !isNaN(p.value2)) rows.push({ color: target.color2, label: root.label2, value: root.format(p.value2) })
        const at = root.mapToItem(null, p.x, Math.min(p.y, p.y2 ?? p.y))
        GraphTip.show(root, at.x, at.y, timeText(p.time), rows, usage.length > 0 ? qsTr("Click to see what was using it") : "")
    }
    onHoveringChanged: refresh()
    onVisibleChanged: refresh()
    Component.onDestruction: GraphTip.hide(root)
    Connections {
        target: root.target
        enabled: root.hovering
        function onViewUpdated() { root.refresh() } // the line moved under a still pointer
    }

    HoverHandler {
        id: hover
        onPointChanged: if (hovered) root.refresh()
    }

    // Crosshair and the points it's on
    Rectangle {
        visible: root.point !== null && !isNaN(root.point.value)
        x: root.point ? Math.round(root.point.x) : 0
        width: 1
        height: parent.height
        color: Theme.textFaint
        opacity: 0.8
    }
    component Dot: Rectangle {
        property real cx
        property real cy
        width: 10; height: 10; radius: 5
        x: cx - 5; y: cy - 5
        color: Theme.surface
        border.width: 2.5
    }
    Dot {
        visible: root.point !== null && !isNaN(root.point.value)
        cx: root.point ? root.point.x : 0
        cy: root.point ? root.point.y : 0
        border.color: root.target.color
    }
    Dot {
        visible: root.point !== null && root.point.y2 !== undefined && !isNaN(root.point.value2)
        cx: root.point ? root.point.x : 0
        cy: root.point ? root.point.y2 ?? 0 : 0
        border.color: root.target.color2
    }

    // The stretch being dragged over
    Rectangle {
        visible: drag.selecting
        x: Math.max(0, Math.min(drag.fromX, drag.toX))
        width: Math.min(parent.width, Math.max(drag.fromX, drag.toX)) - x
        height: parent.height
        radius: Theme.radiusSmall
        color: Theme.tint(root.target.color, 0.16)
        border.width: 1
        border.color: Theme.tint(root.target.color, 0.6)
    }
    MouseArea {
        id: drag
        property real fromX: 0
        property real toX: 0
        property bool selecting: false
        anchors.fill: parent
        enabled: root.zoomable || root.usage.length > 0
        acceptedButtons: Qt.LeftButton
        // Only a sideways drag belongs to the graph; an up-and-down one still scrolls the page
        preventStealing: selecting
        onPressed: mouse => { fromX = toX = mouse.x }
        onPositionChanged: mouse => {
            toX = mouse.x
            if (Math.abs(toX - fromX) > 8) selecting = root.zoomable
        }
        onReleased: {
            if (selecting) root.target.zoomTo(fromX, toX)
            else if (root.usage.length > 0 && !again) {
                // Zoomed in, it might be the first half of a double-click back out
                if (root.target.zoomed) askSoon.start()
                else root.ask(toX)
            }
            selecting = again = false
        }
        property bool again: false
        Timer { id: askSoon; interval: 260; onTriggered: root.ask(drag.toX) }
        onCanceled: selecting = false
        onDoubleClicked: {
            askSoon.stop()
            again = true
            root.target.resetZoom()
        }
    }
}
