import QtQuick

// Coloured dot and label over a value: the key for a graph or meter.
Column {
    id: root
    property color color: Theme.blue
    property string label
    property string value
    property bool large: false
    spacing: 2

    Row {
        spacing: 6
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 8; height: 8; radius: 4
            color: root.color
        }
        Text {
            text: root.label
            color: Theme.textMuted
            font { family: Theme.font; pixelSize: Theme.textSmall }
        }
    }
    Text {
        leftPadding: 14
        text: root.value
        color: Theme.text
        font { family: Theme.font; pixelSize: root.large ? 20 : Theme.textBody; weight: Font.Medium }
    }
}
