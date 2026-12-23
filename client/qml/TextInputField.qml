import QtQuick
import QtQuick.Controls

TextField {
    id: control

    implicitHeight: 28
    leftPadding: 8
    rightPadding: 8
    topPadding: 0
    bottomPadding: 0
    color: Theme.text
    placeholderTextColor: Theme.dim
    selectionColor: Theme.accent
    selectedTextColor: Theme.accentText
    font.family: Theme.font
    font.pixelSize: Theme.size
    verticalAlignment: TextInput.AlignVCenter

    background: Bevel {
        outlined: true
        sunken: true
        color: Theme.bg
        border.color: control.activeFocus ? Theme.accent : Theme.line
    }
}
