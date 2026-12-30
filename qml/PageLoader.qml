import QtQuick
import QtQuick.Layouts

// One page of the window. It's built when it's first shown, and taken down again after a
// while out of sight: everything on a page follows the measurements, so keeping them all
// around would mean updating eleven that nobody sees, every second.
Loader {
    id: root
    readonly property bool showing: StackLayout.isCurrentItem
    property bool lingering: false
    property real place: 0 // how far down it was scrolled
    signal unloaded()

    active: showing || lingering
    onShowingChanged: {
        if (showing) { linger.stop(); lingering = true }
        else linger.restart()
    }
    Component.onCompleted: lingering = showing
    onLoaded: if (place > 0 && item.contentY !== undefined) Qt.callLater(() => {
        if (item) item.contentY = Math.max(0, Math.min(place, item.contentHeight - item.height))
    })
    Timer {
        id: linger
        interval: 60000 // long enough to go back and forth between pages
        onTriggered: {
            root.place = root.item?.contentY ?? 0
            root.lingering = false
            root.unloaded()
        }
    }
}
