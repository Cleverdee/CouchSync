import QtQuick
import QtQuick.Controls

// Seek and volume slider. `label(value)` gives the hover bubble its text.
// `flush`: runs edge to edge with no handle until hovered.
Slider {
    id: control

    property var label: null
    property bool flush: false

    focusPolicy: Qt.NoFocus
    implicitHeight: 18
    padding: 0

    readonly property bool hot: enabled && (hover.hovered || pressed)
    readonly property real hoverPos: Math.max(0, Math.min(1, hover.point.position.x / Math.max(1, width)))
    HoverHandler { id: hover }

    background: Item {
        Bevel {
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width
            height: Theme.bevel ? 6 : Theme.readout ? 6 : control.hot ? 5 : 3
            radius: 0
            outlined: Theme.bevel
            sunken: true
            color: Theme.bevel ? "#ffffff" : Qt.alpha(Theme.text, 0.2)
            Rectangle {
                x: Theme.bevel ? 1 : 0
                y: x
                width: control.visualPosition * (parent.width - 2 * x)
                height: parent.height - 2 * x
                color: Theme.accent
                visible: control.enabled
            }
        }
    }

    handle: Bevel {
        readonly property bool block: Theme.framed
        x: control.visualPosition * (control.width - width)
        anchors.verticalCenter: parent.verticalCenter
        width: block ? 9 : 11
        height: block ? 16 : 11
        radius: block ? 0 : Theme.radius > 0 ? 6 : 0
        color: Theme.bevel ? Theme.surface : Theme.readout ? Theme.text : Theme.accent
        visible: control.enabled && (block || control.hot)
    }

    Rectangle {
        visible: control.label !== null && control.hot
        x: Math.max(2, Math.min(control.width - width - 2, control.hoverPos * control.width - width / 2))
        y: -height - 2
        width: bubble.implicitWidth + 12
        height: 20
        color: Theme.bar
        border.color: Theme.line
        Text {
            id: bubble
            anchors.centerIn: parent
            text: control.label !== null ? control.label(control.from + control.hoverPos * (control.to - control.from)) : ""
            color: Theme.text
            font.family: Theme.font
            font.pixelSize: Theme.small
            font.features: { "tnum": 1 }
        }
    }
}
