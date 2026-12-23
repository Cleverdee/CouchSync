import QtQuick

// A control's face. Flat, outlined or bevelled, whatever the skin does.
Rectangle {
    id: face

    property bool sunken: false
    property bool outlined: Theme.framed

    radius: Theme.radius
    border.width: outlined && !Theme.bevel ? 1 : 0
    border.color: Theme.line

    component Edge: Rectangle { visible: Theme.bevel && face.outlined }
    readonly property color lit: "#ffffff"
    readonly property color shade: "#77736b"

    Edge { width: parent.width; height: 1; color: face.sunken ? face.shade : face.lit }
    Edge { width: 1; height: parent.height; color: face.sunken ? face.shade : face.lit }
    Edge { y: parent.height - 1; width: parent.width; height: 1; color: face.sunken ? face.lit : face.shade }
    Edge { x: parent.width - 1; width: 1; height: parent.height; color: face.sunken ? face.lit : face.shade }
}
