import QtQuick
import QtQuick.Layouts
import Mittari

// How long the last boot took and what it waited for, and the programs that start along
// with the desktop.
Flickable {
    id: page
    signal message(string text)
    signal openService(string scope, string name)
    signal openServices(string scope)

    contentHeight: col.implicitHeight + Theme.edge
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    flickDeceleration: 4000
    maximumFlickVelocity: 6000

    WheelScroll { flickable: page }

    readonly property var boot: Startup.boot
    readonly property bool measured: (boot.total ?? 0) > 0
    readonly property var stageInfo: ({
        firmware: { label: qsTr("Firmware"), color: Theme.purple }, loader: { label: qsTr("Boot loader"), color: Theme.cyan },
        kernel: { label: qsTr("Kernel"), color: Theme.green }, initrd: { label: qsTr("Early system"), color: Theme.yellow },
        services: { label: qsTr("Services"), color: Theme.blue }
    })
    function seconds(s) {
        if (s >= 60) return qsTr("%1 min %2 s").arg(Math.floor(s / 60)).arg(Math.round(s % 60))
        return s >= 1 ? qsTr("%1 s").arg(s.toFixed(1)) : qsTr("%1 ms").arg(Math.round(s * 1000))
    }

    readonly property var here: Startup.programs.filter(p => p.notHere === "")
    readonly property var elsewhere: Startup.programs.filter(p => p.notHere !== "")
    property bool showElsewhere: false
    property bool showAllSlow: false
    readonly property int slowShown: showAllSlow ? Startup.slowest.length : Math.min(8, Startup.slowest.length)
    readonly property string configName: Startup.compositorFile.split("/").pop()

    ColumnLayout {
        id: col
        width: page.width - Theme.edge
        spacing: Theme.pad

        // ---- The boot ----
        Card {
            Layout.fillWidth: true
            visible: Services.available
            cardKey: "boot"
            title: qsTr("Last start of the computer")
            subtitle: page.measured ? Qt.formatDateTime(new Date(page.boot.began), "ddd d MMM, hh:mm")
                    : page.boot.state === "running" ? qsTr("Still starting. Open this page again in a moment.")
                    : page.boot.state === "loading" ? qsTr("Asking systemd…") : qsTr("systemd didn't say how long it took")
            icon: Icons.rocket
            accent: Theme.blue
            lobes: 5; hoverLobes: 9
            value: !page.measured ? "" : page.boot.total >= 60 ? page.seconds(page.boot.total) : page.boot.total.toFixed(1)
            unit: page.measured && page.boot.total < 60 ? "s" : ""

            UsageBar {
                visible: page.measured
                Layout.fillWidth: true
                implicitHeight: 22
                gap: 5
                segments: (page.boot.stages ?? []).map(s => ({ value: s.seconds / page.boot.total, color: page.stageInfo[s.key].color }))
            }
            Flow {
                visible: page.measured
                Layout.fillWidth: true
                spacing: 24
                Repeater {
                    model: page.boot.stages ?? []
                    Row {
                        spacing: 8
                        Rectangle { y: 5; width: 8; height: 8; radius: 4; color: page.stageInfo[modelData.key].color }
                        Column {
                            spacing: 1
                            Text { text: page.stageInfo[modelData.key].label; color: Theme.textMuted; font { family: Theme.font; pixelSize: Theme.textSmall } }
                            Text { text: page.seconds(modelData.seconds); color: Theme.text; font { family: Theme.font; pixelSize: Theme.textBody } }
                        }
                    }
                }
            }

            SectionTitle { visible: Startup.slowest.length > 0; text: qsTr("TOOK THE LONGEST") }
            Text {
                visible: Startup.slowest.length > 0
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: qsTr("Services start side by side, so these don't add up. Only the marked ones held up the boot.")
                color: Theme.textMuted
                font { family: Theme.font; pixelSize: Theme.textSmall }
            }
            Column {
                visible: Startup.slowest.length > 0
                Layout.fillWidth: true
                spacing: 2
                Repeater {
                    model: page.slowShown
                    Item {
                        id: slow
                        readonly property var s: Startup.slowest[index] ?? ({ name: "", title: "", description: "", seconds: 0, waited: false, hint: "" })
                        readonly property bool service: s.name.endsWith(".service")
                        width: parent.width
                        height: slowTexts.height + 16

                        // How long, next to the slowest
                        Rectangle {
                            height: parent.height - 2
                            width: Math.max(Theme.radiusMedium * 2, parent.width * slow.s.seconds / Math.max(0.001, Startup.slowest[0]?.seconds ?? 1))
                            radius: Theme.radiusMedium
                            color: Theme.tint(slow.s.waited ? Theme.orange : Theme.blue, sma.containsMouse && slow.service ? 0.22 : 0.13)
                        }
                        Column {
                            id: slowTexts
                            anchors { left: parent.left; leftMargin: 14; right: badge.visible ? badge.left : took.left; rightMargin: 14; verticalCenter: parent.verticalCenter; verticalCenterOffset: -1 }
                            spacing: 1
                            Text {
                                width: parent.width
                                text: slow.s.title
                                elide: Text.ElideRight
                                color: Theme.text
                                font { family: Theme.font; pixelSize: Theme.textBody }
                            }
                            Text {
                                width: parent.width
                                visible: text !== ""
                                text: slow.s.hint || (slow.s.description !== slow.s.title ? slow.s.description : "")
                                wrapMode: slow.s.hint ? Text.WordWrap : Text.NoWrap
                                elide: slow.s.hint ? Text.ElideNone : Text.ElideRight
                                color: Theme.textMuted
                                font { family: Theme.font; pixelSize: Theme.textSmall }
                            }
                        }
                        Rectangle {
                            id: badge
                            visible: slow.s.waited
                            anchors { right: took.left; rightMargin: 14; verticalCenter: slowTexts.verticalCenter }
                            width: held.implicitWidth + 20; height: 24; radius: 12
                            color: Theme.tint(Theme.orange, 0.2)
                            Text {
                                id: held
                                anchors.centerIn: parent
                                text: qsTr("Held up the boot")
                                color: Theme.orange
                                font { family: Theme.font; pixelSize: 11; weight: Font.Medium }
                            }
                        }
                        Text {
                            id: took
                            anchors { right: parent.right; rightMargin: 14; verticalCenter: slowTexts.verticalCenter }
                            width: 64
                            horizontalAlignment: Text.AlignRight
                            text: page.seconds(slow.s.seconds)
                            color: Theme.text
                            font { family: Theme.font; pixelSize: Theme.textBody; weight: Font.Medium }
                        }
                        MouseArea {
                            id: sma
                            anchors.fill: parent
                            enabled: slow.service
                            hoverEnabled: true
                            cursorShape: slow.service ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onClicked: page.openService("system", slow.s.name)
                        }
                    }
                }
            }
            Button {
                visible: Startup.slowest.length > 8
                Layout.alignment: Qt.AlignHCenter
                kind: "text"
                text: page.showAllSlow ? qsTr("Show fewer") : qsTr("Show %1 more").arg(Startup.slowest.length - 8)
                onClicked: page.showAllSlow = !page.showAllSlow
            }
        }

        // ---- Autostart entries ----
        Card {
            Layout.fillWidth: true
            cardKey: "programs"
            title: qsTr("Programs that start when you log in")
            subtitle: page.here.length === 0 ? qsTr("None") : qsTr("%1 of %2 turned on").arg(page.here.filter(p => p.on).length).arg(page.here.length)
            icon: Icons.play
            accent: Theme.green
            lobes: 7; hoverLobes: 4

            Rectangle {
                visible: Startup.started === "no" && page.here.some(p => p.on)
                Layout.fillWidth: true
                implicitHeight: warning.height + 24
                radius: Theme.radiusLarge
                color: Theme.tint(Theme.yellow, 0.14)
                Icon {
                    id: warningIcon
                    anchors { left: parent.left; leftMargin: 14; verticalCenter: parent.verticalCenter }
                    path: Icons.info
                    size: 20
                    color: Theme.yellow
                }
                Text {
                    id: warning
                    anchors { left: warningIcon.right; leftMargin: 12; right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
                    wrapMode: Text.WordWrap
                    text: qsTr("Nothing starts these in this session. %1 leaves that to others, such as uwsm or dex, so they stay closed whatever is set here.")
                          .arg(Startup.compositor || qsTr("This desktop"))
                    color: Theme.text
                    font { family: Theme.font; pixelSize: Theme.textSmall }
                }
            }

            Column {
                Layout.fillWidth: true
                spacing: 2
                Repeater {
                    model: page.here.length + (page.showElsewhere ? page.elsewhere.length : 0)
                    Item {
                        id: prog
                        readonly property bool other: index >= page.here.length
                        readonly property var p: (other ? page.elsewhere[index - page.here.length] : page.here[index])
                                                 ?? ({ id: "", name: "", icon: "", detail: "", on: false, own: false, notHere: "" })
                        width: parent.width
                        height: 54
                        AppIcon {
                            id: progIcon
                            anchors { left: parent.left; leftMargin: 4; verticalCenter: parent.verticalCenter }
                            size: 30
                            name: prog.p.icon
                            label: prog.p.name
                            opacity: prog.p.on && !prog.other ? 1 : 0.45
                        }
                        Column {
                            anchors { left: progIcon.right; leftMargin: 14; right: prog.other ? parent.right : sw.left; rightMargin: 14; verticalCenter: parent.verticalCenter }
                            spacing: 1
                            Text {
                                width: parent.width
                                text: prog.p.name
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                color: prog.p.on && !prog.other ? Theme.text : Theme.textMuted
                                font { family: Theme.font; pixelSize: Theme.textBody }
                            }
                            Text {
                                width: parent.width
                                text: [prog.p.notHere, prog.p.own ? "" : qsTr("Came with the system"), prog.p.detail].filter(t => t).join("  ·  ")
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                color: Theme.textMuted
                                font { family: Theme.font; pixelSize: Theme.textSmall }
                            }
                        }
                        Switch {
                            id: sw
                            visible: !prog.other
                            anchors { right: parent.right; rightMargin: 4; verticalCenter: parent.verticalCenter }
                            checked: prog.p.on
                            onToggled: {
                                const name = prog.p.name, on = !prog.p.on
                                const error = Startup.setOn(prog.p.id, on)
                                page.message(error !== "" ? error : on && Startup.started === "no" ? qsTr("%1 is turned on").arg(name)
                                             : on ? qsTr("%1 starts the next time you log in").arg(name)
                                                                       : qsTr("%1 no longer starts when you log in").arg(name))
                            }
                        }
                    }
                }
            }
            Text {
                visible: page.here.length === 0
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: qsTr("Programs with a setting like \"open at login\" show up here once it's on.")
                color: Theme.textMuted
                font { family: Theme.font; pixelSize: Theme.textSmall }
            }
            Button {
                visible: page.elsewhere.length > 0
                Layout.alignment: Qt.AlignHCenter
                kind: "text"
                text: page.showElsewhere ? qsTr("Hide the ones for other desktops") : qsTr("Show %1 that don't apply here").arg(page.elsewhere.length)
                onClicked: page.showElsewhere = !page.showElsewhere
            }
        }

        // ---- The compositor's config ----
        Card {
            Layout.fillWidth: true
            visible: Startup.compositor !== "" && Startup.compositorFile !== ""
            cardKey: "compositor"
            title: qsTr("Started by %1").arg(Startup.compositor)
            subtitle: Startup.commands.length > 0 ? qsTr("From its config, so change them there") : qsTr("Its config doesn't start any programs")
            icon: Icons.layers
            accent: Theme.purple
            lobes: 6; hoverLobes: 10

            Column {
                Layout.fillWidth: true
                spacing: 2
                Repeater {
                    model: Startup.commands
                    Item {
                        width: parent.width
                        height: 54
                        AppIcon {
                            id: cmdIcon
                            anchors { left: parent.left; leftMargin: 4; verticalCenter: parent.verticalCenter }
                            size: 30
                            name: modelData.icon
                            label: modelData.title
                        }
                        Column {
                            anchors { left: cmdIcon.right; leftMargin: 14; right: where.left; rightMargin: 14; verticalCenter: parent.verticalCenter }
                            spacing: 1
                            Text {
                                width: parent.width
                                text: modelData.title
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                color: Theme.text
                                font { family: Theme.font; pixelSize: Theme.textBody }
                            }
                            Text {
                                width: parent.width
                                text: modelData.command
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                color: Theme.textMuted
                                font { family: Theme.mono; pixelSize: Theme.textSmall }
                            }
                        }
                        Text {
                            id: where
                            anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
                            text: qsTr("%1, line %2").arg(modelData.file.split("/").pop()).arg(modelData.line)
                            color: Theme.textFaint
                            font { family: Theme.font; pixelSize: Theme.textSmall }
                        }
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                Button {
                    kind: "text"
                    icon: Icons.folder
                    text: qsTr("Open %1").arg(page.configName)
                    onClicked: if (!Qt.openUrlExternally("file://" + encodeURI(Startup.compositorFile))) page.message(qsTr("No program opened %1").arg(Startup.compositorFile))
                }
            }
        }

        // ---- Services ----
        Card {
            Layout.fillWidth: true
            visible: Services.available
            cardKey: "services"
            title: qsTr("Services")
            subtitle: qsTr("Programs in the background, looked after by systemd")
            icon: Icons.services
            accent: Theme.orange
            lobes: 9; hoverLobes: 6

            SettingRow {
                title: qsTr("At boot")
                description: qsTr("The system's, whoever logs in")
                Button { kind: "tonal"; text: qsTr("Show"); onClicked: page.openServices("system") }
            }
            SettingRow {
                title: qsTr("When you log in")
                description: qsTr("Your own")
                Button { kind: "tonal"; text: qsTr("Show"); onClicked: page.openServices("user") }
            }
        }
    }
}
