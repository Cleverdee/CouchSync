import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import CouchSync

// Right-hand room panel: invite, who's here, chat.
Rectangle {
    id: panel

    property RoomClient room
    signal leaveRequested()
    signal releaseFocus()
    signal copyRequested()

    function addChat(name, text, mine) {
        chatModel.append({ who: name, body: text, mine: mine })
        if (chatModel.count > 200)
            chatModel.remove(0)
        chatList.positionViewAtEnd()
    }
    function clearChat() { chatModel.clear() }

    color: Theme.bg

    component Label: Text {
        color: Theme.text
        font.family: Theme.font
        font.pixelSize: Theme.size
        textFormat: Text.PlainText
        elide: Text.ElideRight
    }
    component Rule: Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.line }

    ListModel { id: chatModel }
    Rectangle { width: 1; height: parent.height; color: Theme.line; z: 1 }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 1
        spacing: 0

        // ---- invite ----
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            color: Theme.bar
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 6
                spacing: 6
                Label { Layout.fillWidth: true; text: panel.room.prettyCode; font.family: "Consolas"; font.pixelSize: 15 }
                PushButton { text: "Copy invite"; onClicked: panel.copyRequested() }
                IconButton { iconName: "leave"; tip: panel.room.isHost ? "Close room" : "Leave room"; onClicked: panel.leaveRequested() }
            }
        }
        Rule { }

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
            Layout.topMargin: 6
            Layout.bottomMargin: 8
            spacing: 0
            ToggleRow {
                visible: panel.room.isHost
                Layout.fillWidth: true
                text: "Only I control playback"
                on: panel.room.hostOnly
                onToggledByUser: panel.room.setHostOnly(!panel.room.hostOnly)
            }
            ToggleRow {
                visible: panel.room.isHost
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
        }

        TextInputField {
            id: chatInput
            Layout.fillWidth: true
            Layout.margins: 8
            placeholderText: "Message"
            maximumLength: 500
            onAccepted: {
                if (text.trim() !== "")
                    panel.room.sendChat(text.trim())
                text = ""
            }
            Keys.onEscapePressed: panel.releaseFocus()
        }
    }
}
