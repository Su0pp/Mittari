import QtQuick
import QtQuick.Layouts

// Icon, label and value in a row; the value wraps.
RowLayout {
    id: root
    property string icon
    property string label
    property string value
    property color valueColor: Theme.text
    property int labelWidth: 96
    Layout.fillWidth: true
    spacing: 10
    Icon { Layout.alignment: Qt.AlignTop; Layout.topMargin: 1; path: root.icon; size: 16; color: Theme.textMuted; visible: root.icon !== "" }
    Text {
        Layout.preferredWidth: root.labelWidth
        Layout.alignment: Qt.AlignTop
        text: root.label
        color: Theme.textMuted
        wrapMode: Text.Wrap
        font { family: Theme.font; pixelSize: Theme.textSmall }
    }
    Text {
        Layout.fillWidth: true
        text: root.value
        color: root.valueColor
        wrapMode: Text.Wrap
        font { family: Theme.font; pixelSize: Theme.textSmall; weight: Font.Medium }
    }
}
