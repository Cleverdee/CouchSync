import QtQuick
import QtQuick.Controls

AbstractButton {
    id: control

    property string iconName
    property string tip
    property bool active: false
    property bool framed: Theme.framed
    property real iconSize: 18

    focusPolicy: Qt.NoFocus // keys must keep going to the window's key handler
    implicitWidth: 32
    implicitHeight: 28
    Accessible.name: tip

    contentItem: Item {
        opacity: control.enabled ? 1 : 0.35
        Icon {
            anchors.centerIn: parent
            anchors.horizontalCenterOffset: Theme.bevel && control.down ? 1 : 0
            anchors.verticalCenterOffset: Theme.bevel && control.down ? 1 : 0
            name: control.iconName
            size: control.iconSize
            color: control.active && !Theme.bevel ? Theme.accent : Theme.text
        }
    }
    background: Bevel {
        outlined: control.framed
        sunken: control.down || control.active
        color: control.hovered && control.enabled ? Theme.hover : control.framed ? Theme.surface : "transparent"
    }

    ToolTip {
        id: toolTip
        visible: control.hovered && control.tip !== ""
        delay: 600
        padding: 5
        text: control.tip
        contentItem: Text {
            text: toolTip.text
            color: Theme.text
            font.family: Theme.font
            font.pixelSize: Theme.small
        }
        background: Rectangle { color: Theme.bar; border.color: Theme.line }
    }
}
