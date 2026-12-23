import QtQuick

// Pill-shaped search box. Escape clears it.
Rectangle {
    id: root
    property alias text: input.text
    property string placeholder: qsTr("Search")
    signal accepted()
    signal downPressed()
    signal upPressed()
    signal escaped() // Escape in an empty box

    function focusField() { input.forceActiveFocus(); input.selectAll() }
    // Adds typed text and puts the cursor after it.
    function type(t) { input.text += t; input.forceActiveFocus(); input.cursorPosition = input.text.length }

    implicitWidth: 300
    implicitHeight: 40
    radius: height / 2
    color: input.activeFocus ? Theme.surfaceHighest : Theme.surfaceHigh
    border.width: input.activeFocus ? 2 : 0
    border.color: Theme.blue
    Behavior on color { ColorAnimation { duration: Theme.fast } }

    Icon {
        id: icon
        anchors { left: parent.left; leftMargin: 14; verticalCenter: parent.verticalCenter }
        path: Icons.search
        size: 20
        color: input.activeFocus ? Theme.blue : Theme.textMuted
    }

    TextInput {
        id: input
        anchors { left: icon.right; leftMargin: 10; right: clear.left; rightMargin: 4; verticalCenter: parent.verticalCenter }
        color: Theme.text
        selectionColor: Theme.primaryContainer
        selectedTextColor: Theme.primaryContainerText
        font { family: Theme.font; pixelSize: Theme.textBody }
        clip: true
        Keys.onEscapePressed: event => {
            if (text !== "") text = ""
            else { focus = false; root.escaped() }
        }
        Keys.onDownPressed: root.downPressed()
        Keys.onUpPressed: root.upPressed()
        onAccepted: root.accepted()

        Text {
            anchors.verticalCenter: parent.verticalCenter
            visible: input.text === ""
            text: root.placeholder
            color: Theme.textFaint
            font: input.font
        }
    }

    IconButton {
        id: clear
        anchors { right: parent.right; rightMargin: 4; verticalCenter: parent.verticalCenter }
        size: 32
        iconSize: 18
        visible: input.text !== ""
        icon: Icons.close
        onClicked: { input.text = ""; input.forceActiveFocus() }
        container: "transparent"
    }
}
