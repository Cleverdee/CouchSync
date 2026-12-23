import QtQuick
import QtQuick.Controls

AbstractButton {
    id: control

    property string iconName
    property bool primary: false
    property bool active: false
    property bool flat: false // no face until hovered
    readonly property color ink: primary && !Theme.bevel ? Theme.accentText
                               : active && !Theme.bevel ? Theme.accent : Theme.text

    focusPolicy: Qt.TabFocus
    implicitHeight: 28
    implicitWidth: row.implicitWidth + 24
    font.family: Theme.font
    font.pixelSize: Theme.size
    Keys.onReturnPressed: clicked()

    contentItem: Item {
        opacity: control.enabled ? 1 : 0.45
        Row {
            id: row
            anchors.centerIn: parent
            spacing: 6
            Icon {
                visible: control.iconName !== ""
                anchors.verticalCenter: parent.verticalCenter
                name: control.iconName
                size: 16
                color: control.ink
            }
            Text {
                visible: text !== ""
                anchors.verticalCenter: parent.verticalCenter
                text: control.text
                font: control.font
                color: control.ink
            }
        }
    }
    background: Bevel {
        outlined: Theme.framed && !control.flat || control.visualFocus
        sunken: control.down || control.active
        border.color: control.visualFocus ? Theme.accent : Theme.line
        color: control.primary && !Theme.bevel ? (control.hovered ? Qt.lighter(Theme.accent, 1.1) : Theme.accent)
             : control.hovered && control.enabled ? Theme.hover : control.flat ? "transparent" : Theme.surface
    }
}
