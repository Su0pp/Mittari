import QtQuick
import QtQuick.Layouts
import Mittari

// systemd services: the system's or your own, with search, filters and a details pane.
Item {
    id: page
    signal message(string text)
    signal openProcess(int pid)

    readonly property bool hasSelection: Services.selectedName !== ""

    function focusSearch() { search.focusField() }
    // Selects a service and scrolls to it (from search)
    function reveal(scope, name) {
        search.text = ""
        Services.reveal(scope, name)
        showSelected.restart()
    }
    function showAtBoot(scope) {
        search.text = ""
        Services.scope = scope
        Services.show = "boot"
        list.positionViewAtBeginning()
    }
    // The list may still be on its way when the page has only just opened
    Timer {
        id: showSelected
        interval: 150
        onTriggered: if (Services.selectedRow >= 0) list.positionViewAtIndex(Services.selectedRow, ListView.Center)
    }

    function conditionColor(c) {
        return c === "failed" ? Theme.red : c === "changing" ? Theme.yellow : c === "running" ? Theme.green
             : c === "done" ? Theme.cyan : Theme.textFaint
    }

    // Runs an action, asking first when the desktop depends on the service
    function act(verb, name, title) {
        const go = () => verb === "enable" || verb === "disable" ? Services.setEnabled(name, verb === "enable") : Services.run(verb, name)
        if (!Services.vital(name) || (verb !== "stop" && verb !== "restart" && verb !== "disable")) { go(); return }
        dialog.ask(verb === "stop" ? qsTr("Stop %1?").arg(title) : verb === "restart" ? qsTr("Restart %1?").arg(title) : qsTr("Don't start %1 by itself?").arg(title),
                   verb === "disable" ? qsTr("Your desktop or logging in may depend on it. Without it, the computer may start to a text console.")
                                      : qsTr("Your desktop or logging in may depend on it. This can close your session, and anything unsaved is lost."),
                   verb === "stop" ? qsTr("Stop service") : verb === "restart" ? qsTr("Restart service") : qsTr("Turn off"), go)
    }

    Connections {
        target: Services
        function onFinished(verb, title, error) {
            const mine = Services.scope === "user"
            const did = { start: qsTr("Started %1"), stop: qsTr("Stopped %1"), restart: qsTr("Restarted %1"), reload: qsTr("%1 reloaded its settings"),
                          reset: qsTr("Cleared the failure of %1"), enable: mine ? qsTr("%1 now starts when you log in") : qsTr("%1 now starts at boot"),
                          disable: mine ? qsTr("%1 no longer starts when you log in") : qsTr("%1 no longer starts at boot") }
            const not = { start: qsTr("%1 didn't start"), stop: qsTr("%1 didn't stop"), restart: qsTr("%1 didn't restart"), reload: qsTr("%1 didn't reload"),
                          reset: qsTr("The failure of %1 wasn't cleared"), enable: qsTr("That setting of %1 wasn't changed"), disable: qsTr("That setting of %1 wasn't changed") }
            page.message(error === "" ? did[verb].arg(title) : not[verb].arg(title) + ". " + error)
        }
    }
    // A log-in service of your own starts with your session, not at boot
    readonly property string bootLabel: Services.scope === "user" ? qsTr("At login") : qsTr("At boot")

    function moveSelection(step) {
        const row = Math.max(0, Math.min(Services.count - 1, Services.selectedRow + step))
        const name = Services.nameAt(row)
        if (name === "") return
        Services.selectedName = name
        list.positionViewAtIndex(row, ListView.Contain)
    }

    RowLayout {
        anchors { fill: parent; rightMargin: Theme.edge; bottomMargin: Theme.edge }
        spacing: Theme.pad

        // ---- List ----
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: Theme.radiusXL
            color: Theme.surface
            border.width: 1
            border.color: Theme.outlineDim

            RowLayout {
                id: toolbar
                anchors { top: parent.top; left: parent.left; right: parent.right; margins: Theme.pad }
                spacing: 10
                SearchField {
                    id: search
                    Layout.fillWidth: true
                    Layout.maximumWidth: 380
                    placeholder: qsTr("Search services")
                    onTextChanged: Services.filterText = text
                    onDownPressed: { list.forceActiveFocus(); if (Services.selectedRow < 0) page.moveSelection(1) }
                }
                Item { Layout.fillWidth: true }
                Segmented {
                    options: [{ label: qsTr("System"), value: "system" }, { label: qsTr("Yours"), value: "user" }]
                    current: Services.scope
                    onPicked: v => Services.scope = v
                }
            }
            RowLayout {
                id: filters
                anchors { top: toolbar.bottom; topMargin: 10; left: parent.left; right: parent.right; leftMargin: Theme.pad; rightMargin: Theme.pad }
                spacing: 8
                component Filter: FilterChip {
                    property string key
                    property string label
                    text: label + "  " + (Services.counts[key] ?? 0)
                    checked: Services.show === key
                    onToggled: Services.show = checked ? "all" : key
                }
                Filter { key: "running"; label: qsTr("Running"); icon: Icons.play }
                Filter { key: "failed"; label: qsTr("Failed"); icon: Icons.alert }
                Filter { key: "boot"; label: page.bootLabel; icon: Icons.power }
                Item { Layout.fillWidth: true }
                Text {
                    visible: table.width > 480
                    text: Services.count === (Services.counts.all ?? 0) ? qsTr("%1 services").arg(Services.count)
                                                                       : qsTr("%1 of %2").arg(Services.count).arg(Services.counts.all ?? 0)
                    color: Theme.textMuted
                    font { family: Theme.font; pixelSize: Theme.textSmall }
                }
            }

            component SortHeader: Item {
                id: sh
                property string key
                property string label
                readonly property bool on: Services.sortKey === key
                Layout.fillHeight: true
                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 4
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: sh.label
                        color: sh.on ? Theme.blue : hma.containsMouse ? Theme.text : Theme.textMuted
                        font { family: Theme.font; pixelSize: Theme.textSmall; weight: sh.on ? Font.DemiBold : Font.Medium }
                    }
                    Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: sh.on
                        path: Services.sortDescending ? Icons.sortDown : Icons.sortUp
                        size: 14
                        color: Theme.blue
                    }
                }
                MouseArea {
                    id: hma
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: Services.sortBy(sh.key)
                }
            }
            readonly property int stateWidth: 104
            readonly property int bootWidth: 104
            id: table

            RowLayout {
                id: headers
                anchors { top: filters.bottom; topMargin: 10; left: parent.left; right: parent.right; leftMargin: 24; rightMargin: 24 }
                height: 32
                spacing: 0
                SortHeader { Layout.fillWidth: true; key: "name"; label: qsTr("Name") }
                SortHeader { Layout.preferredWidth: table.stateWidth; key: "state"; label: qsTr("Status") }
                SortHeader { Layout.preferredWidth: table.bootWidth; key: "boot"; label: page.bootLabel }
            }
            Rectangle {
                id: rule
                anchors { top: headers.bottom; left: parent.left; right: parent.right; leftMargin: Theme.pad; rightMargin: Theme.pad }
                height: 1
                color: Theme.outlineDim
            }

            ListView {
                id: list
                anchors { top: rule.bottom; topMargin: 4; left: parent.left; right: parent.right; bottom: parent.bottom; bottomMargin: 8 }
                clip: true
                model: Services
                reuseItems: true
                boundsBehavior: Flickable.StopAtBounds
                keyNavigationEnabled: false
                // The selection is the model's. ListView's own would follow a row that moves, and
                // animate an invisible highlight to it for many frames after every update.
                currentIndex: -1
                highlightFollowsCurrentItem: false
                focus: true
                WheelScroll { flickable: list }

                delegate: Item {
                    id: row
                    required property string unit
                    required property string title
                    required property string description
                    required property string condition
                    required property string stateText
                    required property string bootText
                    required property bool boot
                    required property bool busy
                    readonly property bool chosen: unit === Services.selectedName
                    width: ListView.view.width
                    height: 54

                    Rectangle {
                        anchors { fill: parent; leftMargin: 6; rightMargin: 6; topMargin: 1; bottomMargin: 1 }
                        radius: row.chosen ? height / 2 : Theme.radiusMedium
                        color: row.chosen ? Theme.primaryContainer : Theme.text
                        opacity: row.chosen ? 1 : ma.containsMouse ? 0.05 : 0
                        Behavior on radius { NumberAnimation { duration: Theme.medium; easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.springFast } }
                    }
                    RowLayout {
                        anchors { fill: parent; leftMargin: 24; rightMargin: 24 }
                        spacing: 0
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.rightMargin: 12
                            spacing: 1
                            Text {
                                Layout.fillWidth: true
                                text: row.title
                                textFormat: Text.PlainText
                                color: row.chosen ? Theme.primaryContainerText : Theme.text
                                elide: Text.ElideMiddle
                                font { family: Theme.font; pixelSize: Theme.textBody; weight: row.chosen ? Font.Medium : Font.Normal }
                            }
                            Text {
                                Layout.fillWidth: true
                                visible: text !== ""
                                text: row.description
                                textFormat: Text.PlainText
                                color: row.chosen ? Theme.tint(Theme.primaryContainerText, 0.75) : Theme.textMuted
                                elide: Text.ElideRight
                                font { family: Theme.font; pixelSize: Theme.textSmall }
                            }
                        }
                        Row {
                            Layout.preferredWidth: table.stateWidth
                            spacing: 8
                            Rectangle {
                                anchors.verticalCenter: parent.verticalCenter
                                width: 8; height: 8; radius: 4
                                color: page.conditionColor(row.condition)
                                SequentialAnimation on opacity {
                                    running: row.busy
                                    loops: Animation.Infinite
                                    alwaysRunToEnd: true
                                    NumberAnimation { to: 0.2; duration: 400 }
                                    NumberAnimation { to: 1; duration: 400 }
                                }
                            }
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: row.stateText
                                color: row.chosen ? Theme.primaryContainerText : row.condition === "failed" ? Theme.red
                                     : row.condition === "stopped" ? Theme.textMuted : Theme.text
                                font { family: Theme.font; pixelSize: Theme.textSmall + 1 }
                            }
                        }
                        Text {
                            Layout.preferredWidth: table.bootWidth
                            text: row.bootText
                            color: row.chosen ? Theme.primaryContainerText : row.boot ? Theme.text : Theme.textMuted
                            font { family: Theme.font; pixelSize: Theme.textSmall + 1 }
                        }
                    }
                    MouseArea {
                        id: ma
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        onClicked: mouse => {
                            Services.selectedName = row.unit
                            list.forceActiveFocus()
                            if (mouse.button === Qt.RightButton) menu.openAt(row, mouse.x, mouse.y)
                        }
                    }
                }

                Keys.onUpPressed: page.moveSelection(-1)
                Keys.onDownPressed: page.moveSelection(1)
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_PageDown) page.moveSelection(10)
                    else if (event.key === Qt.Key_PageUp) page.moveSelection(-10)
                    else if (event.key === Qt.Key_Home) page.moveSelection(-Services.count)
                    else if (event.key === Qt.Key_End) page.moveSelection(Services.count)
                    else if (event.key === Qt.Key_Escape) Services.selectedName = ""
                    else if (event.text.length === 1 && event.text.trim() !== "" && !(event.modifiers & Qt.ControlModifier)) search.type(event.text)
                    else return
                    event.accepted = true
                }

                Rectangle {
                    visible: list.contentHeight > list.height
                    anchors { right: parent.right; rightMargin: 3 }
                    width: 4
                    radius: 2
                    color: Theme.outline
                    opacity: list.moving ? 0.9 : 0.4
                    y: list.visibleArea.yPosition * list.height
                    height: Math.max(24, list.visibleArea.heightRatio * list.height)
                    Behavior on opacity { NumberAnimation { duration: Theme.medium } }
                }
            }

            // Nothing to list
            Column {
                anchors.centerIn: list
                visible: list.count === 0 && (Services.loaded || !Services.available)
                spacing: 12
                ExpressiveShape {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 64; height: 64
                    color: Theme.surfaceHighest
                    lobesA: 7; depthA: 0.1
                    Icon {
                        anchors.centerIn: parent
                        path: Services.error !== "" || !Services.available ? Icons.services : Services.filterText !== "" ? Icons.search : Icons.check
                        size: 28
                        color: Theme.textFaint
                    }
                }
                Text {
                    width: Math.min(implicitWidth, list.width - 40)
                    anchors.horizontalCenter: parent.horizontalCenter
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    text: !Services.available ? qsTr("This computer doesn't use systemd")
                        : Services.error !== "" ? Services.error
                        : Services.filterText !== "" ? qsTr("No services match “%1”").arg(Services.filterText)
                        : Services.show === "failed" ? qsTr("Nothing has failed") : qsTr("No services here")
                    textFormat: Text.PlainText
                    color: Theme.textMuted
                    font { family: Theme.font; pixelSize: Theme.textBody }
                }
            }
        }

        // ---- Details ----
        Item {
            Layout.fillHeight: true
            Layout.preferredWidth: page.hasSelection ? 420 : 0
            visible: Layout.preferredWidth > 1
            clip: true
            Behavior on Layout.preferredWidth { NumberAnimation { duration: Theme.slow; easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.springDefault } }

            ServiceDetails {
                width: 420
                height: parent.height
                opacity: page.hasSelection ? 1 : 0
                conditionColor: page.conditionColor(s.condition ?? "")
                userScope: Services.scope === "user"
                Behavior on opacity { NumberAnimation { duration: Theme.medium } }
                onCloseRequested: Services.selectedName = ""
                onAct: verb => page.act(verb, s.name, s.title)
                onOpenProcess: pid => page.openProcess(pid)
                onCopyLog: { page.copy(Services.journal.text()); page.message(qsTr("Log copied")) }
            }
        }
    }

    function copy(text) { clip.text = text; clip.selectAll(); clip.copy(); clip.text = "" }
    TextEdit { id: clip; visible: false }

    ContextMenu {
        id: menu
        readonly property var s: Services.selected
        items: [
            { text: qsTr("Start"), icon: Icons.play, action: "start", enabled: !s.up && s.canStart === true && !s.masked },
            { text: qsTr("Stop"), icon: Icons.end, action: "stop", enabled: s.up === true && s.canStop === true },
            { text: qsTr("Restart"), icon: Icons.restart, action: "restart", enabled: s.canStart === true && s.canStop === true && !s.masked },
            { text: s.boot ? qsTr("Don't start %1").arg(page.bootLabel.toLowerCase()) : qsTr("Start %1").arg(page.bootLabel.toLowerCase()),
              icon: Icons.power, action: s.boot ? "disable" : "enable", enabled: s.canToggle === true },
            { separator: true },
            { text: qsTr("Copy name"), icon: Icons.copy, action: "copy" }
        ]
        onTriggered: action => {
            if (action === "copy") { page.copy(s.name); page.message(qsTr("Name copied")) }
            else page.act(action, s.name, s.title)
        }
    }
    ConfirmDialog { id: dialog }
}
