import QtQuick
import QtQuick.Controls

// Minimize / maximize / close, drawn by the skin.
AbstractButton {
    id: control

    property string kind // "min" | "max" | "restore" | "close"
    property bool hot: hovered      // the maximize button gets these from WindowFrame
    property bool pushed: down
    readonly property bool closing: kind === "close" && hot && !Theme.bevel
    readonly property color ink: Theme.bevel ? "#000000" : closing ? "#ffffff" : Theme.titleText

    focusPolicy: Qt.NoFocus
    implicitWidth: Theme.bevel ? 20 : 44
    implicitHeight: Theme.bevel ? 18 : 32
    Accessible.name: ({ min: "Minimize", max: "Maximize", restore: "Restore", close: "Close" })[kind]

    contentItem: Item {
        Icon {
            anchors.centerIn: parent
            name: "caption-" + control.kind
            size: Theme.bevel ? 12 : 16
            stroke: Theme.bevel ? 3 : 1.6
            color: control.ink
        }
    }
    background: Bevel {
        radius: 0
        outlined: Theme.bevel
        sunken: control.pushed
        color: Theme.bevel ? Theme.surface
             : control.closing ? (control.pushed ? "#9e1d12" : "#c42b1c")
             : control.hot ? Qt.alpha(Theme.titleText, control.pushed ? 0.22 : 0.13) : "transparent"
    }
}
