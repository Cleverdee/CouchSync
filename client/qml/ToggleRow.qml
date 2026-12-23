import QtQuick
import QtQuick.Controls

// Check box with a label. Shows `on`; the owner changes it in onToggledByUser.
AbstractButton {
    id: control

    property bool on: false
    property string hint
    signal toggledByUser()

    focusPolicy: Qt.TabFocus
    implicitHeight: labels.implicitHeight + 8
    Accessible.role: Accessible.CheckBox
    Accessible.checked: on
    onClicked: toggledByUser()

    background: null
    contentItem: Item {
        Bevel {
            id: box
            y: 5
            width: 15
            height: 15
            radius: Math.min(Theme.radius, 2)
            outlined: true
            sunken: true
            color: control.on && !Theme.bevel ? Theme.accent : Theme.bg
            border.color: control.on || control.visualFocus ? Theme.accent : Theme.dim
            Icon {
                visible: control.on
                anchors.centerIn: parent
                name: "check"
                size: 13
                stroke: 3
                color: Theme.bevel ? Theme.text : Theme.accentText
            }
        }
        Column {
            id: labels
            x: 24
            y: 3
            width: parent.width - x
            Text {
                width: parent.width
                text: control.text
                color: Theme.text
                font.family: Theme.font
                font.pixelSize: Theme.size
                wrapMode: Text.Wrap
            }
            Text {
                visible: control.hint !== ""
                width: parent.width
                text: control.hint
                color: Theme.dim
                font.family: Theme.font
                font.pixelSize: Theme.small
                wrapMode: Text.Wrap
            }
        }
    }
}
