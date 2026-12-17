import QtQuick

// An app's icon from the icon theme; without one, a cookie shape with the name's
// first letter in a colour picked from the name.
Item {
    id: root
    property string name   // icon name or path
    property string label  // for the fallback
    property real size: 24

    implicitWidth: size
    implicitHeight: size

    Image {
        id: img
        anchors.fill: parent
        source: root.name !== "" ? "image://appicon/" + encodeURIComponent(root.name) : ""
        sourceSize: Qt.size(Math.ceil(root.size * 2), Math.ceil(root.size * 2))
        smooth: true
        mipmap: true
        visible: status === Image.Ready
    }

    ExpressiveShape {
        anchors.fill: parent
        visible: img.status !== Image.Ready
        readonly property color accent: Theme.nameColor(root.label)
        color: Theme.tint(accent, 0.2)
        lobesA: 4 + (root.label.length % 5); depthA: 0.08
        Text {
            anchors.centerIn: parent
            text: root.label.length ? root.label.charAt(0).toUpperCase() : "?"
            color: parent.accent
            font { family: Theme.font; pixelSize: root.size * 0.48; weight: Font.DemiBold }
        }
    }
}
