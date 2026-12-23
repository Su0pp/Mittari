import QtQuick
import QtQuick.Layouts

// A label with an optional explanation on the left and a control on the right.
// Placed with anchors rather than a RowLayout, which could leave the control where it was
// while the explanation still wrapped over more lines.
Item {
    id: root
    property string icon
    property string title
    property string description
    default property alias control: slot.data

    Layout.fillWidth: true
    implicitHeight: Math.max(texts.height, slot.height)

    Icon {
        id: badge
        anchors { left: parent.left; top: texts.top; topMargin: 2 }
        visible: root.icon !== ""
        path: root.icon
        size: 20
        color: Theme.textMuted
    }
    Column {
        id: texts
        anchors { left: badge.visible ? badge.right : parent.left; leftMargin: badge.visible ? 14 : 0; right: slot.left; rightMargin: 14; verticalCenter: parent.verticalCenter }
        spacing: 2
        Text {
            width: parent.width
            text: root.title
            color: Theme.text
            wrapMode: Text.Wrap
            font { family: Theme.font; pixelSize: Theme.textBody; weight: Font.Medium }
        }
        Text {
            width: parent.width
            visible: text !== ""
            text: root.description
            color: Theme.textMuted
            wrapMode: Text.Wrap
            font { family: Theme.font; pixelSize: Theme.textSmall }
        }
    }
    Item {
        id: slot
        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
        width: childrenRect.width
        height: childrenRect.height
    }
}
