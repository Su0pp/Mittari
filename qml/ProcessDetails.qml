import QtQuick
import QtQuick.Layouts
import Mittari

// Side pane for the selected process: live CPU and memory graphs, facts,
// priority, and the actions.
Rectangle {
    id: root
    readonly property var p: ProcessModel.selected
    readonly property bool ended: p.ended === true
    readonly property bool paused: p.stateCode === "T"
    readonly property bool isApp: (p.members ?? 0) > 0 // several processes together

    signal endRequested()
    signal killRequested()
    signal pauseRequested(bool pause)
    signal niceRequested(int nice)
    signal closeRequested()

    radius: Theme.radiusXL
    color: Theme.surface
    border.width: 1
    border.color: Theme.outlineDim

    component Fact: RowLayout {
        property string icon
        property string label
        property string value
        Layout.fillWidth: true
        spacing: 10
        Icon { Layout.alignment: Qt.AlignTop; Layout.topMargin: 1; path: parent.icon; size: 16; color: Theme.textMuted }
        Text {
            Layout.preferredWidth: 78
            Layout.alignment: Qt.AlignTop
            text: parent.label
            color: Theme.textMuted
            font { family: Theme.font; pixelSize: Theme.textSmall }
        }
        Text {
            Layout.fillWidth: true
            text: parent.value
            color: Theme.text
            wrapMode: Text.Wrap
            font { family: Theme.font; pixelSize: Theme.textSmall; weight: Font.Medium }
        }
    }

    function ago(date) {
        const s = (Date.now() - date.getTime()) / 1000
        return s < 60 ? qsTr("just now") : qsTr("%1 ago").arg(SystemMonitor.formatDuration(s))
    }

    Flickable {
        id: flick
        WheelScroll { flickable: flick }
        anchors { fill: parent; bottomMargin: actions.height + Theme.edge * 2 }
        contentHeight: col.implicitHeight + Theme.edge * 2
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        ColumnLayout {
            id: col
            x: Theme.edge
            y: Theme.edge
            width: flick.width - Theme.edge * 2
            spacing: 14

            // Header
            RowLayout {
                Layout.fillWidth: true
                spacing: 14
                Item {
                    implicitWidth: 56; implicitHeight: 56
                    ExpressiveShape {
                        anchors.fill: parent
                        color: Theme.surfaceHighest
                        lobesA: 9; depthA: 0.07
                    }
                    AppIcon { anchors.centerIn: parent; size: 32; name: root.p.icon ?? ""; label: root.p.name ?? "" }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text {
                        Layout.fillWidth: true
                        text: root.p.name ?? ""
                        color: Theme.text
                        elide: Text.ElideRight
                        font { family: Theme.font; pixelSize: Theme.textTitle + 2; weight: Font.Medium }
                    }
                    Text {
                        Layout.fillWidth: true
                        text: root.isApp ? qsTr("%1 processes  ·  %2").arg(root.p.members).arg(root.p.user) : qsTr("PID %1  ·  %2").arg(root.p.pid ?? "").arg(root.p.user ?? "")
                        color: Theme.textMuted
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

            // State
            Flow {
                visible: !root.isApp || root.ended || root.paused || (root.p.flatpak ?? "") !== ""
                Layout.fillWidth: true
                spacing: 8
                StatChip {
                    visible: !root.isApp || root.ended || root.paused
                    readonly property color c: root.ended ? Theme.red : root.paused ? Theme.yellow
                                             : root.p.stateCode === "R" ? Theme.green : Theme.textMuted
                    icon: Icons.info
                    iconColor: c
                    value: root.p.state ?? ""
                    valueColor: c
                }
                StatChip {
                    visible: (root.p.flatpak ?? "") !== ""
                    icon: Icons.folder
                    value: qsTr("Flatpak")
                }
            }

            // CPU
            RowLayout {
                Layout.fillWidth: true
                Legend { Layout.fillWidth: true; color: Theme.blue; label: qsTr("Processor"); large: true
                         value: root.ended ? "–" : (root.p.cpu ?? 0).toFixed(1) + " %" }
                Legend { Layout.fillWidth: true; color: Theme.purple; label: qsTr("Memory"); large: true
                         value: root.ended ? "–" : SystemMonitor.formatBytes(root.p.memory ?? 0) }
            }
            GraphFrame {
                Layout.preferredHeight: 96
                Layout.fillHeight: false
                series: ProcessModel.selectedCpu
                color: Theme.blue
                minScale: 5
            }
            GraphFrame {
                Layout.preferredHeight: 96
                Layout.fillHeight: false
                series: ProcessModel.selectedMemory
                color: Theme.purple
                minScale: 16 * 1024 * 1024
                binaryScale: true
                formatScale: v => SystemMonitor.formatBytes(v, 0)
                formatValue: v => SystemMonitor.formatBytes(v)
            }

            // Disk
            RowLayout {
                visible: root.p.ioOk === true
                Layout.fillWidth: true
                Legend { Layout.fillWidth: true; color: Theme.yellow; label: qsTr("Disk read")
                         value: SystemMonitor.formatRate(root.p.readRate ?? 0) + "  ·  " + SystemMonitor.formatBytes(root.p.readTotal ?? 0) }
                Legend { Layout.fillWidth: true; color: Theme.orange; label: qsTr("Disk write")
                         value: SystemMonitor.formatRate(root.p.writeRate ?? 0) + "  ·  " + SystemMonitor.formatBytes(root.p.writeTotal ?? 0) }
            }

            Rectangle { Layout.fillWidth: true; Layout.topMargin: 2; height: 1; color: Theme.outlineDim }

            Fact {
                icon: Icons.calendar
                label: qsTr("Started")
                value: root.p.started ? Qt.formatDateTime(root.p.started, "d MMM, hh:mm") + "  ·  " + root.ago(root.p.started) : ""
            }
            Fact {
                visible: (root.p.shared ?? 0) > 0 && !root.ended
                icon: Icons.memory
                label: qsTr("Shared")
                value: qsTr("%1 more, counted for the other programs that use it too").arg(SystemMonitor.formatBytes(root.p.shared ?? 0))
            }
            Fact {
                visible: !root.isApp
                icon: Icons.parent
                label: qsTr("Parent")
                value: (root.p.parentName ?? "") !== "" ? qsTr("%1 (%2)").arg(root.p.parentName).arg(root.p.ppid) : String(root.p.ppid ?? "")
            }
            Fact { icon: Icons.threads; label: qsTr("Threads"); value: String(root.p.threads ?? "") }
            Fact { visible: !root.isApp; icon: Icons.folder; label: qsTr("Program"); value: (root.p.exe ?? "") !== "" ? root.p.exe : qsTr("Not readable") }

            // Command line, selectable
            ColumnLayout {
                visible: !root.isApp
                Layout.fillWidth: true
                spacing: 6
                RowLayout {
                    Icon { path: Icons.terminal; size: 16; color: Theme.textMuted }
                    Text { text: qsTr("Command"); color: Theme.textMuted; font { family: Theme.font; pixelSize: Theme.textSmall } }
                }
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: cmd.implicitHeight + 20
                    radius: Theme.radiusMedium
                    color: Theme.bg
                    TextEdit {
                        id: cmd
                        anchors { fill: parent; margins: 10 }
                        readOnly: true
                        selectByMouse: true
                        wrapMode: TextEdit.WrapAnywhere
                        text: (root.p.cmdline ?? "") !== "" ? root.p.cmdline : "[" + (root.p.commandName ?? "") + "]"
                        color: Theme.textDim
                        selectionColor: Theme.primaryContainer
                        selectedTextColor: Theme.primaryContainerText
                        font { family: Theme.mono; pixelSize: Theme.textSmall }
                    }
                }
            }

            // Priority
            ColumnLayout {
                visible: !root.isApp
                Layout.fillWidth: true
                spacing: 8
                RowLayout {
                    Layout.fillWidth: true
                    Icon { path: Icons.tune; size: 16; color: Theme.textMuted }
                    Text {
                        Layout.fillWidth: true
                        text: qsTr("Priority")
                        color: Theme.textMuted
                        font { family: Theme.font; pixelSize: Theme.textSmall }
                    }
                    Text {
                        text: qsTr("nice %1").arg(root.p.nice ?? 0)
                        color: Theme.textFaint
                        font { family: Theme.font; pixelSize: Theme.textSmall }
                    }
                }
                Segmented {
                    Layout.fillWidth: true
                    enabled: !root.ended
                    options: [
                        { label: qsTr("Lowest"), value: 19 },
                        { label: qsTr("Low"), value: 10 },
                        { label: qsTr("Normal"), value: 0 },
                        { label: qsTr("High"), value: -10 }
                    ]
                    current: root.p.nice ?? 0
                    onPicked: v => root.niceRequested(v)
                }
            }
        }
    }

    // Actions stay at the bottom
    Row {
        id: actions
        anchors { bottom: parent.bottom; bottomMargin: Theme.edge; horizontalCenter: parent.horizontalCenter }
        spacing: 8
        visible: !root.ended
        Button {
            kind: "tonal"
            icon: root.paused ? Icons.resume : Icons.stop
            text: root.paused ? qsTr("Resume") : qsTr("Pause")
            onClicked: root.pauseRequested(!root.paused)
        }
        Button { kind: "tonal"; icon: Icons.end; text: qsTr("End"); onClicked: root.endRequested() }
        Button { kind: "danger"; icon: Icons.kill; text: qsTr("Kill"); onClicked: root.killRequested() }
    }
    Text {
        anchors { bottom: parent.bottom; bottomMargin: Theme.edge + 10; horizontalCenter: parent.horizontalCenter }
        visible: root.ended
        text: root.isApp ? qsTr("This app has ended") : qsTr("This process has ended")
        color: Theme.textMuted
        font { family: Theme.font; pixelSize: Theme.textBody }
    }
}
