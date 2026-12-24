import QtQuick
import QtQuick.Shapes

// Line icons drawn on a 24x24 grid, so they take the skin's colour and stay sharp at any scale.
Item {
    id: icon

    property string name
    property color color: Theme.text
    property real size: 18
    property real stroke: 1.7

    readonly property var filled: ["play", "pause", "next", "previous", "stop"]
    readonly property bool isFilled: filled.indexOf(name) >= 0
    readonly property var paths: ({
        "caption-min": "M5 12.5 H19",
        "caption-max": "M5.5 5.5 H18.5 V18.5 H5.5 Z",
        "caption-restore": "M4.5 8.5 H15.5 V19.5 H4.5 Z M8.5 8.5 V4.5 H19.5 V15.5 H15.5",
        "caption-close": "M5.5 5.5 L18.5 18.5 M18.5 5.5 L5.5 18.5",
        play: "M7 4.6 L19.5 12 L7 19.4 Z",
        pause: "M6.5 5 H10 V19 H6.5 Z M14 5 H17.5 V19 H14 Z",
        stop: "M6 6 H18 V18 H6 Z",
        next: "M5 5.5 L15 12 L5 18.5 Z M16.6 5.5 H19 V18.5 H16.6 Z",
        previous: "M19 5.5 L9 12 L19 18.5 Z M5 5.5 H7.4 V18.5 H5 Z",
        back: "M12 5 A7.5 7.5 0 1 1 4.9 10 M12 1.8 L8.6 5 L12 8.2",
        forward: "M12 5 A7.5 7.5 0 1 0 19.1 10 M12 1.8 L15.4 5 L12 8.2",
        volume: "M4 9.5 V14.5 H7.5 L12 18.5 V5.5 L7.5 9.5 Z M15.5 9 A4.2 4.2 0 0 1 15.5 15 M18 6.3 A8 8 0 0 1 18 17.7",
        muted: "M4 9.5 V14.5 H7.5 L12 18.5 V5.5 L7.5 9.5 Z M16 9.5 L21 14.5 M21 9.5 L16 14.5",
        subtitles: "M5 5 H19 A2 2 0 0 1 21 7 V17 A2 2 0 0 1 19 19 H5 A2 2 0 0 1 3 17 V7 A2 2 0 0 1 5 5 Z M6.5 15.3 H11 M14 15.3 H17.5 M6.5 11.8 H8.5 M11.5 11.8 H17.5",
        audio: "M9 18 V5.5 L19 3.5 V16 M9 18 A2.6 2.6 0 1 1 3.8 18 A2.6 2.6 0 1 1 9 18 M19 16 A2.6 2.6 0 1 1 13.8 16 A2.6 2.6 0 1 1 19 16",
        fullscreen: "M4 9 V4 H9 M15 4 H20 V9 M20 15 V20 H15 M9 20 H4 V15",
        windowed: "M9 4 V9 H4 M20 9 H15 V4 M15 20 V15 H20 M4 15 H9 V20",
        people: "M12 9 A3 3 0 1 1 6 9 A3 3 0 1 1 12 9 M3.5 19 A5.5 5.5 0 0 1 14.5 19 M15.5 6.2 A3 3 0 0 1 15.5 11.8 M17 14 A5.5 5.5 0 0 1 20.5 19",
        settings: "M4 7 H12 M18 7 H20 M18 7 A2.5 2.5 0 1 1 13 7 A2.5 2.5 0 1 1 18 7 M4 17 H6 M12 17 H20 M12 17 A2.5 2.5 0 1 1 7 17 A2.5 2.5 0 1 1 12 17",
        copy: "M9 9 H20 V20 H9 Z M15 9 V4 H4 V15 H9",
        close: "M6 6 L18 18 M18 6 L6 18",
        folder: "M3.5 6 H9.5 L11.5 8.5 H20.5 V19 H3.5 Z",
        home: "M4 11 L12 4 L20 11 M6 9.5 V20 H18 V9.5",
        send: "M4 12 H19 M13 6 L19 12 L13 18",
        check: "M5 12.5 L10 17.5 L19 7",
        leave: "M10 4 H5 V20 H10 M10 12 H20 M16 8 L20 12 L16 16",
        chevron: "M9 5 L16 12 L9 19",
        "panel-open": "M3.5 5 H20.5 V19 H3.5 Z M15 5 V19 M10.5 9 L7.5 12 L10.5 15",
        "panel-close": "M3.5 5 H20.5 V19 H3.5 Z M15 5 V19 M7.5 9 L10.5 12 L7.5 15",
        keyboard: "M3 6.5 H21 V17.5 H3 Z M6.5 10 H7 M10 10 H10.5 M13.5 10 H14 M17 10 H17.5 M8 14 H16"
    })

    implicitWidth: size
    implicitHeight: size

    Shape {
        width: 24
        height: 24
        scale: icon.size / 24
        transformOrigin: Item.TopLeft
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeColor: icon.isFilled ? "transparent" : icon.color
            strokeWidth: icon.stroke
            fillColor: icon.isFilled ? icon.color : "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: icon.paths[icon.name] || "" }
        }
    }
}
