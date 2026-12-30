import QtQuick
import QtQuick.Controls.Basic as C
import QtQuick.Templates as T
import Mittari

// The alerts sent lately, opened from the bell in the header. Clicking one goes to its page.
C.Popup {
    id: root
    readonly property var alerts: SystemMonitor.alerts
    property var entries: []
    signal picked(string page, string detail)
    signal settingsRequested()

    function openUnder(item) {
        const p = item.mapToItem(T.Overlay.overlay, item.width, item.height)
        x = Math.round(Math.max(8, Math.min(p.x - width, T.Overlay.overlay.width - width - 8)))
        y = Math.round(p.y + 8)
        entries = alerts.log.map(e => e) // a copy, with what was unread until now
        open()
        alerts.markRead()
    }
    function ago(ms) {
        const d = new Date(ms), now = new Date()
        const s = (now - d) / 1000
        if (s < 60) return qsTr("Just now")
        if (s < 3600) return qsTr("%1 min ago").arg(Math.floor(s / 60))
        if (d.toDateString() === now.toDateString()) return Qt.formatTime(d, "hh:mm")
        return Qt.formatDateTime(d, "ddd d MMM, hh:mm")
    }
    readonly property var kinds: ({
        program: { icon: Icons.cpu, color: Theme.blue }, memory: { icon: Icons.memory, color: Theme.purple },
        heat: { icon: Icons.thermometer, color: Theme.red }, space: { icon: Icons.disk, color: Theme.yellow },
        health: { icon: Icons.heart, color: Theme.red }, service: { icon: Icons.services, color: Theme.orange }
    })

    parent: T.Overlay.overlay
    width: 400
    height: Math.min(implicitHeight, (parent?.height ?? 600) - y - 16)
    padding: 12
    focus: true
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    transformOrigin: C.Popup.TopRight

    enter: Transition {
        NumberAnimation { property: "scale"; from: 0.92; to: 1; duration: Theme.medium; easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.springDefault }
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.fast }
    }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: 100 } }
    background: Rectangle {
        radius: Theme.radiusXL
        color: Theme.surfaceHighest
        border.color: Theme.outline
        border.width: 1
    }

    contentItem: Item {
        implicitHeight: head.height + 8 + (root.entries.length > 0 ? list.contentHeight : none.height)

        Item {
            id: head
            width: parent.width
            height: 40
            Text {
                anchors { left: parent.left; leftMargin: 8; verticalCenter: parent.verticalCenter }
                text: qsTr("Alerts")
                color: Theme.text
                font { family: Theme.font; pixelSize: Theme.textBody + 2; weight: Font.Medium }
            }
            Row {
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                spacing: 4
                Button {
                    visible: root.entries.length > 0
                    kind: "text"
                    text: qsTr("Clear")
                    onClicked: { root.alerts.clearLog(); root.entries = [] }
                }
                IconButton {
                    anchors.verticalCenter: parent.verticalCenter
                    size: 36
                    iconSize: 20
                    icon: Icons.cog
                    container: "transparent"
                    onClicked: { root.close(); root.settingsRequested() }
                }
            }
        }
        Text {
            id: none
            visible: root.entries.length === 0
            anchors { top: head.bottom; topMargin: 8 }
            width: parent.width
            leftPadding: 8; rightPadding: 8; bottomPadding: 12
            wrapMode: Text.WordWrap
            text: root.alerts.options.enabled ? qsTr("Nothing to report. You'll get a notification when something needs a look.")
                                              : qsTr("Alerts are turned off in Settings.")
            color: Theme.textMuted
            font { family: Theme.font; pixelSize: Theme.textSmall + 1 }
        }
        ListView {
            id: list
            anchors { top: head.bottom; topMargin: 8; left: parent.left; right: parent.right; bottom: parent.bottom }
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            spacing: 2
            model: root.entries.length
            WheelScroll { flickable: list }
            delegate: Rectangle {
                id: entry
                readonly property var a: root.entries[index] ?? ({ kind: "", title: "", text: "", time: 0, unread: false })
                readonly property var k: root.kinds[a.kind] ?? ({ icon: Icons.info, color: Theme.blue })
                width: ListView.view.width
                height: texts.height + 20
                radius: Theme.radiusLarge
                color: Theme.tint(Theme.text, ma.pressed ? 0.1 : ma.containsMouse ? 0.06 : 0)

                Rectangle {
                    id: badge
                    anchors { left: parent.left; leftMargin: 8; top: parent.top; topMargin: 10 }
                    width: 36; height: 36
                    radius: entry.a.unread ? Theme.radiusMedium : 18
                    color: Theme.tint(entry.k.color, 0.2)
                    Icon { anchors.centerIn: parent; path: entry.k.icon; size: 20; color: entry.k.color }
                }
                Column {
                    id: texts
                    anchors { left: badge.right; leftMargin: 12; right: parent.right; rightMargin: 10; top: parent.top; topMargin: 10 }
                    spacing: 2
                    Item {
                        width: parent.width
                        height: title.height
                        Text {
                            id: title
                            width: parent.width - when.width - 10
                            text: entry.a.title
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                            color: Theme.text
                            font { family: Theme.font; pixelSize: Theme.textSmall + 1; weight: entry.a.unread ? Font.DemiBold : Font.Medium }
                        }
                        Text {
                            id: when
                            anchors { right: parent.right; baseline: title.baseline }
                            text: root.ago(entry.a.time)
                            color: entry.a.unread ? entry.k.color : Theme.textFaint
                            font { family: Theme.font; pixelSize: 11 }
                        }
                    }
                    Text {
                        width: parent.width
                        text: entry.a.text
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        color: Theme.textMuted
                        font { family: Theme.font; pixelSize: Theme.textSmall }
                    }
                }
                MouseArea {
                    id: ma
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: { root.close(); root.picked(entry.a.page, entry.a.detail) }
                }
            }
        }
    }
}
