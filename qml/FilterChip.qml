import QtQuick

// M3 filter chip. Turning it on fills it, adds a check, and rounds it into a full pill.
Rectangle {
    id: root
    property string text
    property string icon
    property bool checked: false
    signal toggled()

    implicitWidth: row.implicitWidth + 28
    implicitHeight: 34
    radius: checked ? height / 2 : Theme.radiusSmall
    color: checked ? Theme.secondaryContainer : "transparent"
    border.width: checked ? 0 : 1
    border.color: Theme.outline
    Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.springFast } }
    Behavior on color { ColorAnimation { duration: Theme.fast } }

    Rectangle {
        anchors.fill: parent
        radius: parent.radius
        color: Theme.text
        opacity: ma.pressed ? 0.12 : ma.containsMouse ? 0.07 : 0
    }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 6
        Icon {
            anchors.verticalCenter: parent.verticalCenter
            path: root.checked ? Icons.check : root.icon
            visible: path !== ""
            size: 18
            color: root.checked ? Theme.secondaryContainerText : Theme.textMuted
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: root.text
            color: root.checked ? Theme.secondaryContainerText : Theme.textDim
            font { family: Theme.font; pixelSize: Theme.textSmall; weight: Font.Medium }
        }
    }

    MouseArea {
        id: ma
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.toggled()
    }
}
