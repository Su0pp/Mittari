pragma Singleton
import QtQuick

// What the graph readout shows. There's one bubble for the whole window (GraphBubble in
// Main), so it's never cut off by a card or a scrolling page. A GraphHover fills this in
// while the pointer is over its graph.
QtObject {
    property Item owner: null
    property real px: 0       // the point, in window coordinates
    property real py: 0
    property string time
    property var rows: []     // [{ color, label, value }]

    function show(item, x, y, t, r) { owner = item; px = x; py = y; time = t; rows = r }
    function hide(item) { if (owner === item) owner = null }
}
