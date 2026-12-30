pragma Singleton
import QtQuick

// The question a click on a graph asks: which programs were behind this point? A GraphHover
// fills it in, UsagePopup (once, in Main) answers it.
QtObject {
    property Item owner: null
    property real px: 0      // the point, in window coordinates
    property real py: 0
    property real time: 0    // ms
    property var kinds: []   // [{ kind, label, color }], see AppUsage for the kinds
    signal asked()

    function show(item, x, y, t, k) { owner = item; px = x; py = y; time = t; kinds = k; asked() }
}
