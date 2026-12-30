import QtQuick
import QtQuick.Layouts
import Mittari

// One process in the table. Busy cells get a tinted pill behind the number that
// deepens with the load, so the heavy processes stand out at a glance.
Item {
    id: row
    required property int index
    required property int pid
    required property string name
    required property string commandName
    required property string icon
    required property string user
    required property bool mine
    required property real cpu
    required property real memory
    required property real disk
    required property string state
    required property int depth
    required property bool hasChildren
    required property bool expanded
    required property int members // processes in an app's row, 0 for others

    property bool selected: false
    property bool treeMode: false
    property bool narrow: false // leaves out the user and PID

    signal clicked()
    signal menuRequested(real x, real y)
    signal toggleRequested()

    height: 44

    Rectangle {
        anchors { fill: parent; leftMargin: 6; rightMargin: 6; topMargin: 1; bottomMargin: 1 }
        radius: row.selected ? height / 2 : Theme.radiusMedium
        color: row.selected ? Theme.primaryContainer : Theme.text
        opacity: row.selected ? 1 : ma.containsMouse ? 0.05 : 0
        Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.springFast } }
    }

    component Cell: Item {
        id: cell
        property real frac: 0       // 0..1, how busy
        property color accent: Theme.blue
        property string text
        property bool dim: false
        Layout.fillHeight: true
        Rectangle {
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            width: label.implicitWidth + 16
            height: 26
            radius: height / 2
            color: cell.accent
            opacity: cell.frac < 0.02 ? 0 : Math.min(0.42, 0.1 + cell.frac * 0.6)
        }
        Text {
            id: label
            anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
            text: cell.text
            color: row.selected ? Theme.primaryContainerText : cell.dim ? Theme.textFaint : Theme.text
            font { family: Theme.font; pixelSize: Theme.textSmall + 1 }
        }
    }

    RowLayout {
        anchors { fill: parent; leftMargin: 18; rightMargin: 18 }
        spacing: 0

        Item {
            visible: row.treeMode
            Layout.preferredWidth: row.depth * 18 + 24
            Layout.fillHeight: true
            Icon {
                anchors { right: parent.right; rightMargin: 2; verticalCenter: parent.verticalCenter }
                visible: row.hasChildren
                path: Icons.chevronRight
                size: 18
                rotation: row.expanded ? 90 : 0
                color: row.selected ? Theme.primaryContainerText : Theme.textMuted
                Behavior on rotation { NumberAnimation { duration: Theme.medium; easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.springFast } }
                MouseArea {
                    anchors { fill: parent; margins: -6 }
                    cursorShape: Qt.PointingHandCursor
                    onClicked: row.toggleRequested()
                }
            }
        }

        AppIcon {
            Layout.leftMargin: row.treeMode ? 6 : 0
            size: 24
            name: row.icon
            label: row.name
        }

        Text {
            Layout.fillWidth: true
            Layout.leftMargin: 12
            Layout.rightMargin: 8
            text: row.name
            textFormat: Text.PlainText
            color: row.selected ? Theme.primaryContainerText : Theme.text
            elide: Text.ElideRight
            font { family: Theme.font; pixelSize: Theme.textBody; weight: row.selected ? Font.Medium : Font.Normal }
        }

        // Paused and zombie processes get a small badge
        Rectangle {
            visible: row.state === "T" || row.state === "Z"
            Layout.rightMargin: 8
            implicitWidth: badge.implicitWidth + 14
            implicitHeight: 22
            radius: 11
            color: Theme.tint(row.state === "Z" ? Theme.red : Theme.yellow, 0.18)
            Text {
                id: badge
                anchors.centerIn: parent
                text: row.state === "Z" ? qsTr("Zombie") : qsTr("Paused")
                color: row.state === "Z" ? Theme.red : Theme.yellow
                font { family: Theme.font; pixelSize: 11; weight: Font.Medium }
            }
        }

        Text {
            visible: !row.narrow
            Layout.preferredWidth: Theme.procCols.user
            text: row.user
            color: row.selected ? Theme.primaryContainerText : row.mine ? Theme.textDim : Theme.textMuted
            elide: Text.ElideRight
            font { family: Theme.font; pixelSize: Theme.textSmall + 1 }
        }
        Cell {
            Layout.preferredWidth: Theme.procCols.cpu
            frac: row.cpu / 50
            accent: Theme.blue
            text: row.cpu < 0.05 ? "0" : row.cpu.toFixed(1) + " %"
            dim: row.cpu < 0.05
        }
        Cell {
            Layout.preferredWidth: Theme.procCols.memory
            frac: SystemMonitor.memTotal > 0 ? row.memory / SystemMonitor.memTotal * 4 : 0
            accent: Theme.purple
            text: SystemMonitor.formatBytes(row.memory)
        }
        Cell {
            Layout.preferredWidth: Theme.procCols.disk
            frac: row.disk / (20 * 1024 * 1024)
            accent: Theme.yellow
            text: row.disk < 0 ? "–" : row.disk < 1 ? "0" : SystemMonitor.formatRate(row.disk)
            dim: row.disk < 1
        }
        Text {
            visible: !row.narrow
            Layout.preferredWidth: Theme.procCols.pid
            horizontalAlignment: Text.AlignRight
            rightPadding: 8
            text: row.members > 0 ? "×" + row.members : row.pid
            color: row.selected ? Theme.primaryContainerText : Theme.textMuted
            font { family: Theme.font; pixelSize: Theme.textSmall + 1 }
        }
    }

    MouseArea {
        id: ma
        anchors.fill: parent
        z: -1
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: mouse => {
            row.clicked()
            if (mouse.button === Qt.RightButton)
                row.menuRequested(mouse.x, mouse.y)
        }
        onDoubleClicked: mouse => { if (row.hasChildren && mouse.button === Qt.LeftButton) row.toggleRequested() }
    }
}
