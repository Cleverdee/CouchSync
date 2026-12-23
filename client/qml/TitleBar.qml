import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import CouchSync

// Title bar and main commands in one strip.
Rectangle {
    id: bar

    property RoomClient room
    property string caption
    property bool captionButtons: true
    property bool panelOpen
    property bool maximized
    property bool maxHovered
    property bool maxPressed
    property alias maximizeButton: maxButton
    readonly property list<Item> controls: [commands, minButton, closeButton]
    signal openRequested()
    signal roomRequested()
    signal joinRequested(Item anchor)
    signal settingsRequested()
    signal minimizeRequested()
    signal maximizeRequested()
    signal closeRequested()

    height: 32
    color: Theme.title

    // Commands on the title strip use the title's own ink.
    component Command: AbstractButton {
        id: command
        property bool active: false
        focusPolicy: Qt.NoFocus
        height: bar.height
        leftPadding: 11
        rightPadding: 11
        contentItem: Text {
            text: command.text
            color: Theme.titleText
            opacity: command.enabled ? 1 : 0.5
            font.family: Theme.font
            font.pixelSize: Theme.small
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle { color: command.hovered || command.down || command.active ? Qt.alpha(Theme.titleText, 0.13) : "transparent" }
    }

    Row {
        id: commands
        Command { text: "Open"; onClicked: bar.openRequested() }
        Command {
            text: bar.room.connected ? "Room (" + bar.room.members.length + ")" : bar.room.connecting ? "Cancel connecting" : "Start room"
            active: bar.room.connected && bar.panelOpen
            onClicked: bar.roomRequested()
        }
        Command {
            id: joinCommand
            visible: !bar.room.connected && !bar.room.connecting
            text: "Join room"
            onClicked: bar.joinRequested(joinCommand)
        }
        Command { text: "Settings"; onClicked: bar.settingsRequested() }
    }

    Text {
        // Centred in the window, not in the leftover space.
        readonly property real side: Math.max(commands.width, captionRow.width) + 12
        x: side
        width: bar.width - 2 * side
        height: parent.height
        visible: width > 60
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideMiddle
        text: bar.caption
        textFormat: Text.PlainText
        color: Theme.titleText
        font.family: Theme.font
        font.pixelSize: Theme.small
        font.bold: Theme.bevel
    }

    Row {
        id: captionRow
        visible: bar.captionButtons
        anchors.right: parent.right
        anchors.rightMargin: Theme.bevel ? 6 : 0
        anchors.verticalCenter: parent.verticalCenter
        CaptionButton { id: minButton; kind: "min"; onClicked: bar.minimizeRequested() }
        CaptionButton {
            id: maxButton
            kind: bar.maximized ? "restore" : "max"
            hot: hovered || bar.maxHovered
            pushed: down || bar.maxPressed
            onClicked: bar.maximizeRequested()
        }
        Item { width: Theme.bevel ? 2 : 0; height: 1 }
        CaptionButton { id: closeButton; kind: "close"; onClicked: bar.closeRequested() }
    }

    Rectangle { y: parent.height - 1; width: parent.width; height: 1; color: Theme.line; visible: !Theme.bevel }
}
