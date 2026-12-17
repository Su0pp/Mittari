import QtQuick

// M3 Expressive navigation rail: the chosen page's icon sits in a pill that
// springs open sideways; hovering the others shows a soft state layer.
Item {
    id: root
    property int current: 0
    // [{ icon, label, page, bottom }]; `current` and `picked` use the page index
    property var items: []
    signal picked(int index)

    width: 92

    ExpressiveShape {
        id: logo
        anchors { top: parent.top; topMargin: Theme.edge + 2; horizontalCenter: parent.horizontalCenter }
        width: 52; height: 52
        color: Theme.primaryContainer
        lobesA: 12; depthA: 0.06
        Icon { anchors.centerIn: parent; path: Icons.speed; size: 26; color: Theme.primaryContainerText }
    }

    component RailItem: Item {
        id: item
        property var entry
        readonly property bool chosen: entry.page === root.current
        width: 80
        height: 56

        Rectangle {
            id: pill
            anchors { top: parent.top; horizontalCenter: parent.horizontalCenter }
            height: 32
            width: item.chosen || ma.containsMouse ? 56 : 32
            radius: height / 2
            color: item.chosen ? Theme.primaryContainer : Theme.text
            opacity: item.chosen ? 1 : ma.pressed ? 0.12 : ma.containsMouse ? 0.07 : 0
            Behavior on width { NumberAnimation { duration: Theme.slow; easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.springFast } }
            Behavior on opacity { NumberAnimation { duration: Theme.fast } }
        }
        Icon {
            anchors.centerIn: pill
            path: item.entry.icon
            size: 22
            color: item.chosen ? Theme.primaryContainerText : Theme.textDim
        }
        Text {
            anchors { top: pill.bottom; topMargin: 4; horizontalCenter: parent.horizontalCenter }
            text: item.entry.label
            color: item.chosen ? Theme.text : Theme.textMuted
            font { family: Theme.font; pixelSize: Theme.textSmall; weight: item.chosen ? Font.DemiBold : Font.Medium }
        }
        MouseArea {
            id: ma
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: root.picked(item.entry.page)
        }
    }

    Column {
        anchors { top: logo.bottom; topMargin: 36; horizontalCenter: parent.horizontalCenter }
        spacing: 14
        Repeater {
            model: root.items.filter(i => !i.bottom)
            RailItem { entry: modelData }
        }
    }

    Column {
        anchors { bottom: parent.bottom; bottomMargin: Theme.edge; horizontalCenter: parent.horizontalCenter }
        spacing: 14
        Repeater {
            model: root.items.filter(i => i.bottom)
            RailItem { entry: modelData }
        }
    }
}
