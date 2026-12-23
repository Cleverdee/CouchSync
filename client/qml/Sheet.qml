import QtQuick
import QtQuick.Controls

// Dialog with a skinned caption.
Popup {
    id: sheet

    property string title
    default property alias content: body.data

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(parent.width - 40, 440)
    height: Math.min(parent.height - 40, implicitHeight)
    padding: 1
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    Overlay.modal: Rectangle { color: "#66000000" }
    background: Bevel { outlined: true; color: Theme.bevel ? Theme.bar : Theme.bg; radius: 0 }

    contentItem: Item {
        implicitHeight: caption.height + body.implicitHeight + 32

        Rectangle {
            id: caption
            width: parent.width
            height: 32
            color: Theme.title
            Text {
                x: 12
                height: parent.height
                verticalAlignment: Text.AlignVCenter
                text: sheet.title
                color: Theme.titleText
                font.family: Theme.font
                font.pixelSize: Theme.size
                font.bold: Theme.bevel
            }
            CaptionButton {
                anchors.right: parent.right
                anchors.rightMargin: Theme.bevel ? 6 : 0
                anchors.verticalCenter: parent.verticalCenter
                kind: "close"
                onClicked: sheet.close()
            }
        }
        Flickable {
            anchors.fill: parent
            anchors.topMargin: caption.height
            contentHeight: body.implicitHeight + 32
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            Column {
                id: body
                x: 16
                y: 16
                width: parent.width - 32
                spacing: 16
            }
        }
    }
}
