import QtQuick
import QtQuick.Layouts
import Mittari

// The process table with search, filters and a details pane.
Item {
    id: page
    signal message(string text)

    readonly property bool hasSelection: ProcessModel.selectedPid !== -1

    function focusSearch() { search.focusField() }
    signal pickWindow()
    // Selects a process and scrolls to it (from search, a picked window, or another page).
    function reveal(pid) {
        search.text = ""
        if (!ProcessModel.reveal(pid)) page.message(qsTr("That process has already ended."))
        else showSelected()
    }
    // The same for an app, by name
    function revealApp(name) {
        search.text = ""
        if (!ProcessModel.revealApp(name)) page.message(qsTr("%1 isn't running now.").arg(name))
        else showSelected()
    }
    function showSelected() {
        Qt.callLater(() => {
            if (ProcessModel.selectedRow >= 0)
                list.positionViewAtIndex(ProcessModel.selectedRow, ListView.Center)
        })
    }

    // Runs an action and reports how it went.
    function report(result, done) {
        if (result === "") { if (done) page.message(done) }
        else if (result === "pkexec") page.message(qsTr("Asking for permission…"))
        else page.message(result)
    }
    function confirmEnd(pid, name) {
        if (!Settings.confirmEnd) {
            page.report(ProcessModel.sendSignal(pid, "term"), qsTr("Asked %1 to end").arg(name))
            return
        }
        dialog.icon = Icons.end
        dialog.accent = Theme.orange
        dialog.ask(qsTr("End %1?").arg(name),
                   qsTr("It's asked to close, so it can save its work first. Anything unsaved may still be lost."),
                   pid < -1 ? qsTr("End app") : qsTr("End process"),
                   () => page.report(ProcessModel.sendSignal(pid, "term"), qsTr("Asked %1 to end").arg(name)))
    }
    function confirmKill(pid, name) {
        if (!Settings.confirmEnd) {
            page.report(ProcessModel.sendSignal(pid, "kill"), qsTr("Killed %1").arg(name))
            return
        }
        dialog.icon = Icons.kill
        dialog.accent = Theme.red
        dialog.ask(qsTr("Kill %1?").arg(name),
                   pid < -1 ? qsTr("All its processes are stopped right away, with no chance to save. Use this when ending doesn't work.")
                            : qsTr("It's stopped right away, with no chance to save. Use this when ending doesn't work."),
                   pid < -1 ? qsTr("Kill app") : qsTr("Kill process"),
                   () => page.report(ProcessModel.sendSignal(pid, "kill"), qsTr("Killed %1").arg(name)))
    }
    function pause(pid, name, yes) {
        page.report(ProcessModel.sendSignal(pid, yes ? "stop" : "cont"),
                    yes ? qsTr("Paused %1").arg(name) : qsTr("Resumed %1").arg(name))
    }
    function moveSelection(step) {
        const row = Math.max(0, Math.min(ProcessModel.count - 1, ProcessModel.selectedRow + step))
        const pid = ProcessModel.pidAt(row)
        if (pid !== -1) {
            ProcessModel.selectedPid = pid
            list.positionViewAtIndex(row, ListView.Contain)
        }
    }

    RowLayout {
        anchors { fill: parent; leftMargin: 0; rightMargin: Theme.edge; bottomMargin: Theme.edge }
        spacing: Theme.pad

        // ---- Table ----
        Rectangle {
            id: table
            // No room for every column next to the details in a small window
            readonly property bool narrow: width < 620
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: Theme.radiusXL
            color: Theme.surface
            border.width: 1
            border.color: Theme.outlineDim

            // Toolbar
            RowLayout {
                id: toolbar
                anchors { top: parent.top; left: parent.left; right: parent.right; margins: Theme.pad }
                spacing: 10
                SearchField {
                    id: search
                    Layout.fillWidth: true
                    Layout.minimumWidth: 120
                    Layout.maximumWidth: 300
                    placeholder: qsTr("Search processes")
                    onTextChanged: ProcessModel.filterText = text
                    onDownPressed: { list.forceActiveFocus(); if (!page.hasSelection) page.moveSelection(0) }
                }
                FilterChip {
                    text: qsTr("All users")
                    icon: Icons.users
                    checked: ProcessModel.allUsers
                    onToggled: ProcessModel.allUsers = !ProcessModel.allUsers
                }
                Segmented {
                    options: [{ label: qsTr("Apps"), value: "apps" }, { label: qsTr("List"), value: "list" }, { label: qsTr("Tree"), value: "tree" }]
                    current: ProcessModel.view
                    onPicked: v => ProcessModel.view = v
                }
                FilterChip {
                    // Search and Ctrl+K have it too
                    visible: Windows.compositor !== "" && table.width > 760
                    text: qsTr("Pick a window")
                    icon: Icons.pick
                    onToggled: page.pickWindow()
                }
                Item { Layout.fillWidth: true }
                Text {
                    visible: table.width > 620
                    text: ProcessModel.filterText !== ""
                          ? qsTr("%1 of %2 processes").arg(ProcessModel.shown).arg(ProcessModel.total)
                          : qsTr("%1 processes").arg(ProcessModel.shown)
                    color: Theme.textMuted
                    font { family: Theme.font; pixelSize: Theme.textSmall }
                }
            }

            // Column headers
            component SortHeader: Item {
                id: sh
                property string key
                property string label
                property bool alignRight: true
                readonly property bool on: ProcessModel.sortKey === key
                Layout.fillHeight: true
                Row {
                    anchors { verticalCenter: parent.verticalCenter; right: sh.alignRight ? parent.right : undefined; rightMargin: 8
                              left: sh.alignRight ? undefined : parent.left }
                    spacing: 4
                    layoutDirection: sh.alignRight ? Qt.RightToLeft : Qt.LeftToRight
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: sh.label
                        color: sh.on ? Theme.blue : hma.containsMouse ? Theme.text : Theme.textMuted
                        font { family: Theme.font; pixelSize: Theme.textSmall; weight: sh.on ? Font.DemiBold : Font.Medium }
                    }
                    Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: sh.on
                        path: ProcessModel.sortDescending ? Icons.sortDown : Icons.sortUp
                        size: 14
                        color: Theme.blue
                    }
                }
                MouseArea {
                    id: hma
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: ProcessModel.sortBy(sh.key)
                }
            }

            RowLayout {
                id: headers
                anchors { top: toolbar.bottom; topMargin: 12; left: parent.left; right: parent.right; leftMargin: 18 + 6; rightMargin: 18 + 6 }
                height: 32
                spacing: 0
                SortHeader { Layout.fillWidth: true; key: "name"; label: qsTr("Name"); alignRight: false }
                SortHeader { visible: !table.narrow; Layout.preferredWidth: Theme.procCols.user; key: "user"; label: qsTr("User"); alignRight: false }
                SortHeader { Layout.preferredWidth: Theme.procCols.cpu; key: "cpu"; label: qsTr("CPU") }
                SortHeader { Layout.preferredWidth: Theme.procCols.memory; key: "memory"; label: qsTr("Memory") }
                SortHeader { Layout.preferredWidth: Theme.procCols.disk; key: "disk"; label: qsTr("Disk") }
                SortHeader { visible: !table.narrow; Layout.preferredWidth: Theme.procCols.pid; key: "pid"; label: qsTr("PID") }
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
                model: ProcessModel
                reuseItems: true
                boundsBehavior: Flickable.StopAtBounds
                flickDeceleration: 3000
                maximumFlickVelocity: 8000
                keyNavigationEnabled: false
                // The selection is the model's. ListView's own would follow a row that moves, and
                // animate an invisible highlight to it for many frames after every update.
                currentIndex: -1
                highlightFollowsCurrentItem: false
                focus: true

                WheelScroll { flickable: list }

                delegate: ProcessRow {
                    id: rowItem
                    width: ListView.view.width
                    narrow: table.narrow
                    selected: pid === ProcessModel.selectedPid
                    treeMode: ProcessModel.view === "apps" || (ProcessModel.view === "tree" && ProcessModel.filterText === "")
                    onClicked: { ProcessModel.selectedPid = pid; list.forceActiveFocus() }
                    onToggleRequested: ProcessModel.toggleExpanded(pid)
                    onMenuRequested: (x, y) => {
                        menu.pid = pid
                        menu.name = name
                        menu.paused = state === "T"
                        menu.members = members
                        menu.openAt(rowItem, x, y)
                    }
                }

                Keys.onUpPressed: page.moveSelection(-1)
                Keys.onDownPressed: page.moveSelection(1)
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_PageDown) { page.moveSelection(10); event.accepted = true }
                    else if (event.key === Qt.Key_PageUp) { page.moveSelection(-10); event.accepted = true }
                    else if (event.key === Qt.Key_Home) { page.moveSelection(-ProcessModel.count); event.accepted = true }
                    else if (event.key === Qt.Key_End) { page.moveSelection(ProcessModel.count); event.accepted = true }
                    else if (event.key === Qt.Key_Delete && page.hasSelection) {
                        const s = ProcessModel.selected
                        if (event.modifiers & Qt.ShiftModifier) page.confirmKill(s.pid, s.name)
                        else page.confirmEnd(s.pid, s.name)
                        event.accepted = true
                    } else if ((event.key === Qt.Key_Right || event.key === Qt.Key_Left) && ProcessModel.view !== "list" && page.hasSelection) {
                        const row = list.itemAtIndex(ProcessModel.selectedRow)
                        if (row && row.hasChildren && row.expanded === (event.key === Qt.Key_Left))
                            ProcessModel.toggleExpanded(ProcessModel.selectedPid)
                        event.accepted = true
                    } else if (event.key === Qt.Key_Escape) {
                        ProcessModel.selectedPid = -1
                        event.accepted = true
                    } else if (event.text.length === 1 && event.text.trim() !== "" && !(event.modifiers & Qt.ControlModifier)) {
                        // Typing anywhere in the list starts a search
                        search.type(event.text)
                        event.accepted = true
                    }
                }

                // Scroll indicator
                Rectangle {
                    visible: list.contentHeight > list.height
                    anchors.right: parent.right
                    anchors.rightMargin: 3
                    width: 4
                    radius: 2
                    color: Theme.outline
                    opacity: list.moving ? 0.9 : 0.4
                    y: list.visibleArea.yPosition * list.height
                    height: Math.max(24, list.visibleArea.heightRatio * list.height)
                    Behavior on opacity { NumberAnimation { duration: Theme.medium } }
                }
            }

            // Nothing matches
            Column {
                anchors.centerIn: list
                visible: ProcessModel.count === 0 && ProcessModel.total > 0
                spacing: 12
                ExpressiveShape {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 64; height: 64
                    color: Theme.surfaceHighest
                    lobesA: 7; depthA: 0.1
                    Icon { anchors.centerIn: parent; path: Icons.search; size: 28; color: Theme.textFaint }
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: qsTr("No processes match “%1”").arg(ProcessModel.filterText)
                    color: Theme.textMuted
                    font { family: Theme.font; pixelSize: Theme.textBody }
                }
            }
        }

        // ---- Details ----
        Item {
            Layout.fillHeight: true
            Layout.preferredWidth: page.hasSelection ? 360 : 0
            visible: Layout.preferredWidth > 1
            clip: true
            Behavior on Layout.preferredWidth { NumberAnimation { duration: Theme.slow; easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.springDefault } }

            ProcessDetails {
                width: 360
                height: parent.height
                opacity: page.hasSelection ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: Theme.medium } }
                onCloseRequested: ProcessModel.selectedPid = -1
                onEndRequested: page.confirmEnd(p.pid, p.name)
                onKillRequested: page.confirmKill(p.pid, p.name)
                onPauseRequested: yes => page.pause(p.pid, p.name, yes)
                onNiceRequested: n => page.report(ProcessModel.setNice(p.pid, n), qsTr("Priority of %1 changed").arg(p.name))
            }
        }
    }

    ContextMenu {
        id: menu
        property int pid: -1
        property string name
        property bool paused: false
        property int members: 0
        items: [
            { text: menu.paused ? qsTr("Resume") : qsTr("Pause"), icon: menu.paused ? Icons.resume : Icons.stop, action: "pause" },
            { text: qsTr("End"), icon: Icons.end, action: "end", shortcut: "Del" },
            { text: qsTr("Kill"), icon: Icons.kill, action: "kill", danger: true, shortcut: "Shift+Del" },
        ].concat(menu.members > 0 ? [] : [
            { separator: true },
            { text: qsTr("Copy command"), icon: Icons.copy, action: "copy" },
            { text: qsTr("Copy PID"), icon: Icons.copy, action: "copypid" }
        ])
        onTriggered: action => {
            if (action === "pause") page.pause(pid, name, !paused)
            else if (action === "end") page.confirmEnd(pid, name)
            else if (action === "kill") page.confirmKill(pid, name)
            else if (action === "copy") { clip.text = ProcessModel.selected.cmdline || name; clip.selectAll(); clip.copy(); page.message(qsTr("Command copied")) }
            else if (action === "copypid") { clip.text = String(pid); clip.selectAll(); clip.copy(); page.message(qsTr("PID copied")) }
        }
    }

    // Clipboard helper
    TextEdit { id: clip; visible: false }

    ConfirmDialog { id: dialog }
}
