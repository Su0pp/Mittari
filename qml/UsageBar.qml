import QtQuick

// M3 Expressive linear meter: rounded pieces with small gaps between them,
// the unused rest of the track as the last piece.
Item {
    id: root
    // [{ value: 0..1, color }]
    property var segments: []
    property real gap: 4
    property color trackColor: Theme.surfaceHighest
    implicitHeight: 10

    readonly property var pieces: {
        const parts = []
        let used = 0
        for (const s of segments) {
            const v = Math.max(0, Math.min(1, s.value))
            if (v > 0.003) { parts.push({ v: v, c: s.color }); used += v }
        }
        const rest = Math.max(0, 1 - used)
        if (rest > 0.003) parts.push({ v: rest, c: trackColor })
        const usable = Math.max(0, width - gap * (parts.length - 1))
        const out = []
        let x = 0
        for (let i = 0; i < parts.length; ++i) {
            let w = Math.max(height, usable * parts[i].v)
            if (i === parts.length - 1) w = Math.max(0, width - x)
            out.push({ x: x, w: w, c: parts[i].c })
            x += w + gap
        }
        return out
    }

    // Indexed by count so the pieces are kept, not rebuilt, when values change
    Repeater {
        model: root.pieces.length
        Rectangle {
            readonly property var piece: root.pieces[index] ?? { x: 0, w: 0, c: "transparent" }
            x: piece.x
            width: piece.w
            height: root.height
            radius: height / 2
            color: piece.c
        }
    }
}
