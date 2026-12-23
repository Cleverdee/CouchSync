pragma Singleton
import QtQuick
import QtCore

// The active skin. Skins differ in how the player is built, not only in colour:
//   seek    "edge": seek bar on the top edge of the controls; "row": its own row; "inline": one single row
//   framed  buttons have visible outlines
//   bevel   raised and sunken edges, the way Windows 2000 drew them
//   readout the time sits in a display window
QtObject {
    property Settings store: Settings {
        category: "ui"
        property string skin: "graphite"
    }

    readonly property var skins: [
        { id: "graphite", name: "Graphite", bg: "#1b1b1b", bar: "#262626", surface: "#333333", hover: "#3d3d3d", line: "#3a3a3a",
          text: "#e6e6e6", dim: "#a0a0a0", accent: "#4a90d2", accentText: "#ffffff", title: "#262626", titleText: "#c8c8c8",
          radius: 3, seek: "edge", framed: false, bevel: false, readout: false, font: "Segoe UI" },
        { id: "light", name: "Light", bg: "#ffffff", bar: "#f1f1f1", surface: "#e4e4e4", hover: "#dadada", line: "#d2d2d2",
          text: "#1b1b1b", dim: "#616161", accent: "#0b62b0", accentText: "#ffffff", title: "#f1f1f1", titleText: "#3c3c3c",
          radius: 3, seek: "edge", framed: false, bevel: false, readout: false, font: "Segoe UI" },
        { id: "classic", name: "Classic", bg: "#ffffff", bar: "#d4d0c8", surface: "#d4d0c8", hover: "#dedbd4", line: "#a7a399",
          text: "#000000", dim: "#54514b", accent: "#0a246a", accentText: "#ffffff", title: "#0a246a", titleText: "#ffffff",
          radius: 0, seek: "row", framed: true, bevel: true, readout: false, font: "Tahoma" },
        { id: "deck", name: "Deck", bg: "#141516", bar: "#212326", surface: "#2b2e32", hover: "#363a3f", line: "#474c52",
          text: "#dcdfe2", dim: "#969ca3", accent: "#f0a22e", accentText: "#1a1000", title: "#17181a", titleText: "#969ca3",
          radius: 0, seek: "row", framed: true, bevel: false, readout: true, font: "Bahnschrift" },
        { id: "black", name: "Black", bg: "#000000", bar: "#000000", surface: "#181818", hover: "#222222", line: "#262626",
          text: "#ededed", dim: "#8c8c8c", accent: "#ededed", accentText: "#000000", title: "#000000", titleText: "#8c8c8c",
          radius: 0, seek: "inline", framed: false, bevel: false, readout: false, font: "Segoe UI" }
    ]
    readonly property var skin: skins.find(s => s.id === store.skin) || skins[0]

    readonly property color bg: skin.bg           // content: library, chat, dialogs
    readonly property color bar: skin.bar         // chrome: controls, panel headers
    readonly property color surface: skin.surface // buttons and fields
    readonly property color hover: skin.hover
    readonly property color line: skin.line
    readonly property color text: skin.text
    readonly property color dim: skin.dim
    readonly property color accent: skin.accent
    readonly property color accentText: skin.accentText
    readonly property color title: skin.title
    readonly property color titleText: skin.titleText
    readonly property int radius: skin.radius
    readonly property string seek: skin.seek
    readonly property bool framed: skin.framed
    readonly property bool bevel: skin.bevel
    readonly property bool readout: skin.readout
    readonly property string font: skin.font
    readonly property bool dark: bg.hslLightness < 0.5

    readonly property color good: dark ? "#56b87f" : "#1f7a43"
    readonly property color wait: dark ? "#d9a441" : "#8f5b00"
    readonly property color bad: "#b3362f"

    readonly property int size: 13
    readonly property int small: 12

    function setSkin(id) { store.skin = id }
}
