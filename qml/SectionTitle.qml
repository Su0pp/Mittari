import QtQuick
import QtQuick.Layouts

// Small heading inside a card.
Text {
    Layout.fillWidth: true
    Layout.topMargin: 4
    color: Theme.textMuted
    font { family: Theme.font; pixelSize: Theme.textSmall; weight: Font.DemiBold; letterSpacing: 0.4 }
}
