import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import CouchSync

// Right-hand room panel: invite, who's here, chat. Closing it only hides it (width 0); the content
// keeps its size, so the chat isn't laid out again and stays where it was.
Item {
    id: panel

    property RoomClient room
    readonly property int openWidth: 300
    property bool rulesOpen: false
    signal leaveRequested()
    signal releaseFocus()
    signal copyRequested()
    signal closeRequested()
    signal volumeKey(int step)

    function addChat(name, text, mine) {
        const follow = mine || chatList.atYEnd // don't pull someone away from older messages
        chatModel.append({ who: name, body: text, mine: mine })
        if (chatModel.count > 200)
            chatModel.remove(0)
        if (follow)
            chatList.toEnd()
    }
    function clearChat() { chatModel.clear() }

    clip: true
    onVisibleChanged: if (visible) chatList.toEnd()

    component Label: Text {
        color: Theme.text
        font.family: Theme.font
        font.pixelSize: Theme.size
        textFormat: Text.PlainText
        elide: Text.ElideRight
    }
    component Rule: Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.line }

    ListModel { id: chatModel }
    Rectangle { width: panel.openWidth; height: parent.height; color: Theme.bg }
    Rectangle { width: 1; height: parent.height; color: Theme.line; z: 1 }

    ColumnLayout {
        x: 1
        width: panel.openWidth - 1
        height: parent.height
        spacing: 0

        // ---- header ----
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            color: Theme.bar
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 6
                anchors.rightMargin: 6
                spacing: 4
                IconButton { iconName: "panel-close"; tip: "Hide this panel"; onClicked: panel.closeRequested() }
                Label { Layout.fillWidth: true; Layout.leftMargin: 4; text: "Room" }
                IconButton {
                    visible: panel.room.isHost
                    iconName: "settings"
                    tip: "Room settings"
                    active: panel.rulesOpen
                    onClicked: panel.rulesOpen = !panel.rulesOpen
                }
                IconButton { iconName: "leave"; tip: panel.room.isHost ? "Close room" : "Leave room"; onClicked: panel.leaveRequested() }
            }
        }
        Rule { }

        // ---- invite ----
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: false
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            Layout.topMargin: 10
            Layout.bottomMargin: 4
            Label { Layout.fillWidth: true; text: panel.room.prettyCode; font.family: "Consolas"; font.pixelSize: 16 }
            PushButton { text: "Copy invite"; onClicked: panel.copyRequested() }
        }

        // ---- members ----
        ListView {
            Layout.fillWidth: true
            Layout.topMargin: 6
            Layout.preferredHeight: Math.min(contentHeight, 168)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: panel.room.members
            ScrollBar.vertical: ScrollBar { }

            delegate: Item {
                id: member
                required property var modelData
                readonly property bool ready: modelData.state === "ready"
                width: ListView.view.width
                height: 24
                Label {
                    x: 12
                    width: parent.width - status.width - 30
                    height: parent.height
                    verticalAlignment: Text.AlignVCenter
                    text: member.modelData.name + (member.modelData.host ? " (host)" : member.modelData.isMe ? " (you)" : "")
                }
                Label {
                    id: status
                    anchors.right: parent.right
                    anchors.rightMargin: 12
                    height: parent.height
                    verticalAlignment: Text.AlignVCenter
                    text: !panel.room.media.title ? ""
                        : !member.ready ? "not ready"
                        : Math.abs(member.modelData.driftMs) < 120 ? "in sync" : "catching up"
                    color: member.ready && Math.abs(member.modelData.driftMs) < 120 ? Theme.good : Theme.wait
                    font.pixelSize: Theme.small
                }
            }
        }

        // ---- rules ----
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: false
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            Layout.topMargin: 4
            Layout.bottomMargin: 6
            spacing: 0
            ToggleRow {
                visible: panel.room.isHost && panel.rulesOpen
                Layout.fillWidth: true
                text: "Only I control playback"
                on: panel.room.hostOnly
                onToggledByUser: panel.room.setHostOnly(!panel.room.hostOnly)
            }
            ToggleRow {
                visible: panel.room.isHost && panel.rulesOpen
                Layout.fillWidth: true
                text: "Pause while someone buffers"
                on: panel.room.waitForAll
                onToggledByUser: panel.room.setWaitForAll(!panel.room.waitForAll)
            }
            Label {
                visible: !panel.room.isHost && panel.room.hostOnly
                text: "Only the host controls playback"
                color: Theme.dim
                font.pixelSize: Theme.small
            }
        }
        Rule { }

        // ---- chat ----
        ListView {
            id: chatList
            // Twice: long messages only get their real height once they have been shown.
            function toEnd() { positionViewAtEnd(); Qt.callLater(positionViewAtEnd) }
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: 12
            topMargin: 8
            bottomMargin: 8
            clip: true
            spacing: 4
            boundsBehavior: Flickable.StopAtBounds
            model: chatModel
            ScrollBar.vertical: ScrollBar { }

            delegate: Column {
                id: msg
                required property int index
                required property string who
                required property string body
                required property bool mine
                // The name only shows when the speaker changes.
                readonly property bool sameSpeaker: index > 0 && chatModel.get(index - 1).who === who
                width: ListView.view.width - 12
                topPadding: sameSpeaker ? 0 : 4
                Label { visible: !msg.sameSpeaker; width: parent.width; text: msg.who; color: msg.mine ? Theme.dim : Theme.accent; font.pixelSize: Theme.small }
                Label { width: parent.width; text: msg.body; wrapMode: Text.Wrap; elide: Text.ElideNone }
            }

            Label {
                anchors.centerIn: parent
                visible: chatModel.count === 0
                text: "No messages yet"
                color: Theme.dim
                font.pixelSize: Theme.small
            }
        }
        Rule { }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: false
            Layout.margins: 8
            spacing: 4
            TextInputField {
                id: chatInput
                Layout.fillWidth: true
                placeholderText: "Message"
                maximumLength: 500
                onAccepted: {
                    // Enter on an empty line goes back to the player's keys.
                    if (text.trim() === "")
                        panel.releaseFocus()
                    else
                        panel.room.sendChat(text.trim())
                    text = ""
                }
                Keys.onEscapePressed: panel.releaseFocus()
                Keys.onUpPressed: panel.volumeKey(5)
                Keys.onDownPressed: panel.volumeKey(-5)
            }
            IconButton {
                iconName: "send"
                tip: "Send"
                enabled: chatInput.text.trim() !== ""
                onClicked: chatInput.accepted()
            }
        }
    }
}
