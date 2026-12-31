import QtQuick
import QtQuick.Layouts
import Mittari

// Side pane for the selected service: what state it's in and why, start at boot, facts,
// its log as it's written, and the actions.
Rectangle {
    id: root
    readonly property var s: Services.selected
    property color conditionColor
    property bool userScope: false
    readonly property bool busy: (s.busy ?? "") !== ""

    signal act(string verb)
    signal closeRequested()
    signal openProcess(int pid)
    signal copyLog()

    radius: Theme.radiusXL
    color: Theme.surface
    border.width: 1
    border.color: Theme.outlineDim

    function when(date) {
        const day = date.toDateString() === new Date().toDateString() ? Qt.formatTime(date, "hh:mm") : Qt.formatDateTime(date, "d MMM, hh:mm")
        const sec = (Date.now() - date.getTime()) / 1000
        return day + "  ·  " + (sec < 60 ? qsTr("just now") : qsTr("%1 ago").arg(SystemMonitor.formatDuration(sec)))
    }

    // Header
    RowLayout {
        id: header
        anchors { top: parent.top; left: parent.left; right: parent.right; margins: Theme.edge }
        spacing: 14
        ExpressiveShape {
            implicitWidth: 56; implicitHeight: 56
            color: Theme.tint(root.conditionColor, 0.16)
            lobesA: 9; depthA: 0.07
            Icon { anchors.centerIn: parent; path: Icons.services; size: 26; color: root.conditionColor }
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            Text {
                Layout.fillWidth: true
                text: root.s.title ?? ""
                textFormat: Text.PlainText
                color: Theme.text
                elide: Text.ElideMiddle
                font { family: Theme.font; pixelSize: Theme.textTitle + 2; weight: Font.Medium }
            }
            Text {
                Layout.fillWidth: true
                visible: text !== ""
                text: root.s.description ?? ""
                textFormat: Text.PlainText
                color: Theme.textMuted
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
                font { family: Theme.font; pixelSize: Theme.textSmall }
            }
        }
        IconButton {
            Layout.alignment: Qt.AlignTop
            size: 36
            iconSize: 18
            icon: Icons.close
            tip: qsTr("Close (Esc)")
            onClicked: root.closeRequested()
        }
    }

    // Facts: as tall as they need, but the log keeps some room
    Flickable {
        id: flick
        WheelScroll { flickable: flick }
        anchors { top: header.bottom; topMargin: 14; left: parent.left; right: parent.right }
        height: Math.min(contentHeight, Math.max(120, (actions.y - y) * 0.62))
        contentHeight: col.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        ColumnLayout {
            id: col
            x: Theme.edge
            width: flick.width - Theme.edge * 2
            spacing: 12

            Row {
                spacing: 8
                StatChip {
                    icon: root.s.condition === "failed" ? Icons.alert : Icons.info
                    iconColor: root.conditionColor
                    value: root.s.stateText ?? ""
                    valueColor: root.conditionColor
                }
                StatChip { visible: (root.s.memory ?? -1) > 0; icon: Icons.memory; value: SystemMonitor.formatBytes(root.s.memory ?? 0) }
                StatChip { visible: (root.s.cpu ?? -1) >= 0; icon: Icons.cpu; value: (root.s.cpu ?? 0).toFixed(1) + " %" }
            }

            // Why it failed
            Rectangle {
                visible: (root.s.why ?? "") !== ""
                Layout.fillWidth: true
                implicitHeight: why.implicitHeight + 24
                radius: Theme.radiusLarge
                color: Theme.tint(Theme.red, 0.12)
                RowLayout {
                    id: why
                    anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; leftMargin: 14; rightMargin: 6 }
                    spacing: 8
                    Text {
                        Layout.fillWidth: true
                        text: root.s.why ?? ""
                        color: Theme.text
                        wrapMode: Text.Wrap
                        font { family: Theme.font; pixelSize: Theme.textSmall + 1 }
                    }
                    Button { kind: "text"; text: qsTr("Clear"); enabled: !root.busy; onClicked: root.act("reset") }
                }
            }

            SettingRow {
                icon: Icons.power
                title: root.userScope ? qsTr("Start when you log in") : qsTr("Start at boot")
                description: root.s.masked ? qsTr("It's blocked (masked), so nothing can start it.")
                           : root.s.canToggle ? ""
                           : root.s.fixed ? qsTr("On NixOS this is set in the system's configuration.")
                           : root.s.fileState === "generated" ? qsTr("Made by systemd from other settings, so it can't be changed here.")
                           : root.s.fileState === "static" || root.s.fileState === "indirect" ? qsTr("Other services or events start it when it's needed.")
                           : qsTr("It has no setting for this.")
                Switch {
                    enabled: root.s.canToggle === true && !root.busy
                    checked: root.s.boot === true
                    onToggled: root.act(root.s.boot ? "disable" : "enable")
                }
            }

            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.outlineDim }

            Fact { visible: root.s.since !== undefined; icon: Icons.calendar; label: root.s.up ? qsTr("Started") : qsTr("Stopped"); value: root.s.since ? root.when(root.s.since) : "" }
            RowLayout {
                visible: (root.s.pid ?? 0) > 0
                Layout.fillWidth: true
                spacing: 0
                Fact { icon: Icons.processes; label: qsTr("Main process"); value: String(root.s.pid ?? "") + ((root.s.tasks ?? -1) > 1 ? qsTr("  ·  %1 tasks").arg(root.s.tasks) : "") }
                Button { Layout.topMargin: -10; Layout.bottomMargin: -10; kind: "text"; text: qsTr("Show"); onClicked: root.openProcess(root.s.pid) }
            }
            Fact { visible: (root.s.cpuTime ?? -1) >= 1; icon: Icons.timer; label: qsTr("CPU time"); value: SystemMonitor.formatDuration(root.s.cpuTime ?? 0) }
            Fact { visible: (root.s.restarts ?? 0) > 0; icon: Icons.restart; label: qsTr("Restarts"); value: qsTr("%1 by itself").arg(root.s.restarts ?? 0) }
            Fact { visible: (root.s.runsAs ?? "") !== ""; icon: Icons.account; label: qsTr("Runs as"); value: root.s.runsAs ?? "" }
            Fact { visible: (root.s.triggers ?? []).length > 0; icon: Icons.link; label: qsTr("Started by"); value: (root.s.triggers ?? []).join(", ") }
            Fact { visible: (root.s.file ?? "") !== ""; icon: Icons.folder; label: qsTr("File"); value: root.s.file ?? "" }
            Fact { visible: (root.s.docs ?? []).length > 0; icon: Icons.book; label: qsTr("Manual"); value: (root.s.docs ?? []).join("\n") }
        }
    }

    // Log
    RowLayout {
        id: logHeader
        anchors { top: flick.bottom; topMargin: 12; left: parent.left; right: parent.right; leftMargin: Theme.edge; rightMargin: Theme.edge }
        height: 28
        SectionTitle { Layout.fillWidth: true; text: qsTr("LOG") }
        IconButton {
            visible: Services.journal.count > 0
            size: 28
            iconSize: 16
            icon: Icons.copy
            tip: qsTr("Copy the log")
            onClicked: root.copyLog()
        }
    }
    Rectangle {
        anchors { top: logHeader.bottom; topMargin: 8; left: parent.left; right: parent.right; bottom: actions.top; bottomMargin: Theme.pad
                  leftMargin: Theme.edge; rightMargin: Theme.edge }
        radius: Theme.radiusLarge
        color: Theme.bg

        ListView {
            id: log
            anchors { fill: parent; margins: 10 }
            clip: true
            model: Services.journal
            boundsBehavior: Flickable.StopAtBounds
            spacing: 3
            // Stays at the newest line until you scroll up
            property bool follow: true
            function toEnd() { if (follow) { positionViewAtEnd() } }
            onCountChanged: Qt.callLater(toEnd)
            onHeightChanged: Qt.callLater(toEnd)
            onContentHeightChanged: Qt.callLater(toEnd)
            onMovementEnded: follow = atYEnd
            Connections { target: Services; function onSelectedNameChanged() { log.follow = true } }
            WheelScroll { flickable: log; onScrolled: atEnd => log.follow = atEnd }

            delegate: Item {
                required property string message
                required property var time
                required property int level
                width: ListView.view.width
                height: Math.max(stamp.implicitHeight, msg.implicitHeight)
                Text {
                    id: stamp
                    width: 66
                    text: time.toDateString() === new Date().toDateString() ? Qt.formatTime(time, "hh:mm:ss") : Qt.formatDateTime(time, "d MMM\nhh:mm:ss")
                    color: Theme.textFaint
                    font { family: Theme.mono; pixelSize: 11 }
                }
                Text {
                    id: msg
                    anchors { left: stamp.right; right: parent.right }
                    text: message
                    textFormat: Text.PlainText
                    color: level <= 3 ? Theme.red : level === 4 ? Theme.yellow : Theme.textDim
                    wrapMode: Text.Wrap
                    font { family: Theme.mono; pixelSize: 11 }
                }
            }
        }
        Text {
            anchors.centerIn: parent
            width: parent.width - 40
            visible: log.count === 0 && !Services.journal.loading
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: Services.journal.note !== "" ? Services.journal.note : qsTr("It hasn't written anything to the log.")
            color: Theme.textMuted
            font { family: Theme.font; pixelSize: Theme.textSmall }
        }
    }

    // Actions stay at the bottom
    Row {
        id: actions
        anchors { bottom: parent.bottom; bottomMargin: Theme.edge; horizontalCenter: parent.horizontalCenter }
        spacing: 8
        Button {
            visible: root.s.up !== true
            kind: "filled"
            icon: Icons.play
            text: root.s.busy === "start" ? qsTr("Starting…") : qsTr("Start")
            enabled: !root.busy && root.s.canStart === true && !root.s.masked
            onClicked: root.act("start")
        }
        Button {
            visible: root.s.up === true
            icon: Icons.end
            text: root.s.busy === "stop" ? qsTr("Stopping…") : qsTr("Stop")
            // A start that hangs can be called off
            enabled: (!root.busy || root.s.busy === "start" || root.s.busy === "restart") && root.s.canStop === true
            onClicked: root.act("stop")
        }
        Button {
            visible: root.s.up === true
            icon: Icons.restart
            text: root.s.busy === "restart" ? qsTr("Restarting…") : qsTr("Restart")
            enabled: !root.busy && root.s.canStop === true && root.s.canStart === true
            onClicked: root.act("restart")
        }
        Button {
            visible: root.s.up === true && root.s.canReload === true
            icon: Icons.reload
            text: qsTr("Reload")
            enabled: !root.busy
            onClicked: root.act("reload")
        }
    }
}
