import QtQuick

// A small pill: icon, label, value.
Rectangle {
    id: root
    property string icon
    property string label
    property string value
    property color iconColor: Theme.textMuted
    property color valueColor: Theme.text

    implicitWidth: row.implicitWidth + 24
    implicitHeight: 32
    radius: height / 2
    color: Theme.surfaceHigh

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 6
        Icon { anchors.verticalCenter: parent.verticalCenter; visible: root.icon !== ""; path: root.icon; size: 16; color: root.iconColor }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            visible: text !== ""
            text: root.label
            color: Theme.textMuted
            font { family: Theme.font; pixelSize: Theme.textSmall }
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: root.value
            color: root.valueColor
            font { family: Theme.font; pixelSize: Theme.textSmall; weight: Font.Medium }
        }
    }
}
