pragma Singleton
import QtQuick

// Tokyo Night colours with Material 3 Expressive shapes and motion (same values as Kuva and Kansio).
// Colour names avoid the `on` + capital prefix, which QML reads as a signal handler.
QtObject {
    // Surfaces, darkest to lightest
    readonly property color bgDark: "#16161e"
    readonly property color bg: "#1a1b26"
    readonly property color surface: "#1f2335"
    readonly property color surfaceHigh: "#24283b"
    readonly property color surfaceHighest: "#292e42"
    readonly property color outline: "#3b4261"
    readonly property color outlineDim: "#2a2f45"

    // Text
    readonly property color text: "#c0caf5"
    readonly property color textDim: "#a9b1d6"
    readonly property color textMuted: "#737aa2"
    readonly property color textFaint: "#565f89"

    // Accents
    readonly property color blue: "#7aa2f7"
    readonly property color cyan: "#7dcfff"
    readonly property color purple: "#bb9af7"
    readonly property color magenta: "#ff007c"
    readonly property color green: "#9ece6a"
    readonly property color yellow: "#e0af68"
    readonly property color orange: "#ff9e64"
    readonly property color red: "#f7768e"

    readonly property color primary: blue
    readonly property color primaryText: "#16161e"
    readonly property color primaryContainer: "#2f3f6b"
    readonly property color primaryContainerText: "#c8d8ff"
    readonly property color secondaryContainer: "#3a3360"
    readonly property color secondaryContainerText: "#e3d4ff"

    // Type
    readonly property string font: "Google Sans"
    readonly property int textSmall: 12
    readonly property int textBody: 14
    readonly property int textTitle: 16
    readonly property int textHeadline: 24
    readonly property int textDisplay: 36

    // Shape (M3 Expressive corner scale)
    readonly property int radiusSmall: 8
    readonly property int radiusMedium: 12
    readonly property int radiusLarge: 16
    readonly property int radiusXL: 28
    readonly property int radiusXXL: 48

    // Spacing
    readonly property int gap: 8
    readonly property int pad: 16
    readonly property int edge: 20

    // Motion: expressive springs approximated with overshooting curves
    readonly property int fast: 150
    readonly property int medium: 300
    readonly property int slow: 500
    readonly property var springFast: [0.42, 1.67, 0.21, 0.9, 1, 1]      // spatial, small items
    readonly property var springDefault: [0.38, 1.21, 0.22, 1.0, 1, 1]   // spatial, panels
    readonly property var emphasized: [0.2, 0.0, 0.0, 1.0, 1, 1]         // effects (opacity, colour)

    // Process table column widths (the name column takes the rest)
    readonly property var procCols: ({ user: 112, cpu: 84, memory: 100, disk: 100, pid: 76 })
    readonly property string mono: "monospace"

    // A steady accent for a name, for fallback icons.
    function nameColor(s) {
        const cs = [blue, cyan, purple, green, yellow, orange, red]
        let h = 0
        for (let i = 0; i < s.length; ++i) h = (h * 31 + s.charCodeAt(i)) >>> 0
        return cs[h % cs.length]
    }

    function tint(c, a) { return Qt.rgba(c.r, c.g, c.b, a) }
    // Green when cool, yellow when warm, red when hot.
    function tempColor(t) { return t < 0 ? textMuted : t < 65 ? green : t < 82 ? yellow : red }
}
