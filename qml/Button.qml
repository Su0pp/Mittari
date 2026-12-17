import QtQuick

// Text button: "filled", "tonal", "danger" (filled red) or "text".
// Pressing squeezes it and squares the corners.
Item {
    id: root
    property string text
    property string icon
    property string kind: "tonal"
    property bool enabled: true
    // Fill colour for "filled" and "danger"
    property color accent: kind === "danger" ? Theme.red : Theme.blue
    signal clicked()

    implicitWidth: content.implicitWidth + (kind === "text" ? 24 : 36)
    implicitHeight: 40
    opacity: enabled ? 1 : 0.38

    readonly property color fill: kind === "filled" || kind === "danger" ? accent
                                : kind === "tonal" ? Theme.secondaryContainer : "transparent"
    readonly property color ink: kind === "filled" || kind === "danger" ? Theme.primaryText
                               : kind === "tonal" ? Theme.secondaryContainerText : Theme.blue

    Rectangle {
        anchors.centerIn: parent
        width: parent.width * (mouse.pressed ? 0.95 : 1)
        height: parent.height * (mouse.pressed ? 0.92 : 1)
        radius: mouse.pressed ? Theme.radiusSmall + 2 : height / 2
        color: root.fill
        Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.springFast } }
        Behavior on width { NumberAnimation { duration: Theme.medium; easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.springFast } }
        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            color: root.ink
            opacity: mouse.pressed ? 0.14 : mouse.containsMouse ? 0.08 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.fast } }
        }
    }
    Row {
        id: content
        anchors.centerIn: parent
        spacing: 8
        Icon { anchors.verticalCenter: parent.verticalCenter; visible: root.icon !== ""; path: root.icon; size: 18; color: root.ink }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: root.text
            color: root.ink
            font { family: Theme.font; pixelSize: Theme.textBody; weight: Font.Medium }
        }
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: if (root.enabled) root.clicked()
    }
}
