import QtQuick
import QtQuick.Controls.Basic as C
import QtQuick.Templates as T
import Mittari

// Which programs were behind a point in a graph, opened by clicking on it.
C.Popup {
    id: root
    signal openApp(string name)

    property var parts: []       // [{ kind, label, color, measured, apps }]
    property real from: 0
    property bool above: true
    readonly property bool measured: parts.some(p => p.measured)
    readonly property string kind: parts.length > 0 ? parts[0].kind : ""

    function amount(kind, v) {
        if (kind === "memory") return SystemMonitor.formatBytes(v)
        if (kind.startsWith("disk:") || kind.startsWith("net:")) return SystemMonitor.formatRate(v)
        return v.toFixed(1) + " %"
    }
    // What these numbers leave out
    readonly property string note: kind.startsWith("disk:") ? qsTr("All drives together. System services don't show what they read and write.")
                                 : kind.startsWith("net:") ? qsTr("All networks together. Only TCP can be measured, so not QUIC, which browsers use for many sites.")
                                 : ""

    Connections {
        target: GraphUsage
        function onAsked() {
            root.parts = GraphUsage.kinds.map(k => {
                const u = SystemMonitor.history.usedBy(k.kind, GraphUsage.time)
                root.from = u.from
                return { kind: k.kind, label: k.label, color: k.color, measured: u.measured, apps: u.apps }
            })
            root.open()
        }
    }
    onClosed: GraphUsage.owner = null
    // The page it belongs to was left
    Connections {
        target: GraphUsage.owner
        function onVisibleChanged() { if (!GraphUsage.owner.visible) root.close() }
    }

    parent: T.Overlay.overlay
    width: 340
    padding: 16
    focus: true
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    x: Math.round(Math.max(8, Math.min((parent?.width ?? 0) - width - 8, GraphUsage.px - width / 2)))
    // Next to the point: above it, else below, else wherever it fits
    y: {
        const up = GraphUsage.py - height - 14, down = GraphUsage.py + 18, room = (parent?.height ?? 0) - height - 8
        return Math.round(up >= 8 ? up : Math.max(8, Math.min(down, room)))
    }

    enter: Transition {
        NumberAnimation { property: "scale"; from: 0.92; to: 1; duration: Theme.medium; easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.springDefault }
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.fast }
    }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: 100 } }
    background: Rectangle {
        radius: Theme.radiusXL
        color: Theme.surfaceHighest
        border.color: Theme.outline
        border.width: 1
    }

    contentItem: Column {
        spacing: 10

        Item {
            width: parent.width
            height: 40
            Column {
                anchors { left: parent.left; leftMargin: 4; verticalCenter: parent.verticalCenter }
                spacing: 1
                Text {
                    text: qsTr("What was using it")
                    color: Theme.text
                    font { family: Theme.font; pixelSize: Theme.textBody + 1; weight: Font.Medium }
                }
                Text {
                    readonly property var day: new Date(root.from)
                    text: (day.toDateString() === new Date().toDateString() ? "" : Qt.formatDate(day, "ddd d MMM") + ", ")
                          + qsTr("average from %1 to %2").arg(Qt.formatTime(day, "hh:mm")).arg(Qt.formatTime(new Date(root.from + 60000), "hh:mm"))
                    color: Theme.textMuted
                    font { family: Theme.font; pixelSize: Theme.textSmall }
                }
            }
            IconButton {
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                size: 34
                iconSize: 18
                icon: Icons.close
                container: "transparent"
                onClicked: root.close()
            }
        }

        Repeater {
            model: root.measured ? root.parts.length : 0
            Column {
                id: part
                readonly property var p: root.parts[index] ?? ({ kind: "", label: "", color: "transparent", apps: [] })
                readonly property real most: p.apps.reduce((m, a) => a.name !== "" ? Math.max(m, a.value) : m, 0)
                width: parent.width
                spacing: 2

                Row {
                    visible: root.parts.length > 1
                    leftPadding: 4
                    bottomPadding: 2
                    spacing: 7
                    Rectangle { anchors.verticalCenter: parent.verticalCenter; width: 8; height: 8; radius: 4; color: part.p.color }
                    Text {
                        text: part.p.label
                        color: Theme.textDim
                        font { family: Theme.font; pixelSize: Theme.textSmall; weight: Font.Medium }
                    }
                }
                Text {
                    visible: part.p.apps.length === 0
                    leftPadding: 4
                    text: qsTr("Nothing worth mentioning")
                    color: Theme.textMuted
                    font { family: Theme.font; pixelSize: Theme.textSmall }
                }
                Repeater {
                    model: part.p.apps.length
                    Item {
                        id: app
                        readonly property var a: part.p.apps[index] ?? ({ name: "", icon: "", value: 0 })
                        readonly property bool rest: a.name === ""
                        width: part.width
                        height: rest ? 26 : 36

                        // How much, next to the one that used most
                        Rectangle {
                            visible: !app.rest
                            height: parent.height - 2
                            width: Math.max(height, parent.width * (part.most > 0 ? app.a.value / part.most : 0))
                            radius: Theme.radiusMedium
                            color: Theme.tint(part.p.color, ma.containsMouse ? 0.3 : 0.18)
                        }
                        AppIcon {
                            id: icon
                            visible: !app.rest
                            anchors { left: parent.left; leftMargin: 8; verticalCenter: parent.verticalCenter; verticalCenterOffset: -1 }
                            size: 20
                            name: app.a.icon
                            label: app.a.name
                        }
                        Text {
                            anchors { left: icon.right; leftMargin: 10; right: value.left; rightMargin: 10; verticalCenter: icon.verticalCenter }
                            text: app.rest ? qsTr("Everything else") : app.a.name
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            color: app.rest ? Theme.textMuted : Theme.text
                            font { family: Theme.font; pixelSize: app.rest ? Theme.textSmall : Theme.textSmall + 1 }
                        }
                        Text {
                            id: value
                            anchors { right: parent.right; rightMargin: 10; verticalCenter: icon.verticalCenter }
                            text: root.amount(part.p.kind, app.a.value)
                            color: app.rest ? Theme.textMuted : Theme.text
                            font { family: Theme.font; pixelSize: app.rest ? Theme.textSmall : Theme.textSmall + 1; weight: app.rest ? Font.Normal : Font.Medium }
                        }
                        MouseArea {
                            id: ma
                            anchors.fill: parent
                            enabled: !app.rest
                            hoverEnabled: true
                            cursorShape: app.rest ? Qt.ArrowCursor : Qt.PointingHandCursor
                            onClicked: { root.close(); root.openApp(app.a.name) }
                        }
                    }
                }
            }
        }
        Text {
            visible: !root.measured
            width: parent.width
            leftPadding: 4
            wrapMode: Text.WordWrap
            text: root.from > Date.now() - 90000 ? qsTr("Still measuring. Try again in a few seconds.") : qsTr("Programs weren't recorded for this minute.")
            color: Theme.textMuted
            font { family: Theme.font; pixelSize: Theme.textSmall }
        }
        Text {
            visible: root.measured && root.note !== ""
            width: parent.width
            leftPadding: 4
            wrapMode: Text.WordWrap
            text: root.note
            color: Theme.textFaint
            font { family: Theme.font; pixelSize: 11 }
        }
    }
}
