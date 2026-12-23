import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import CouchSync

Sheet {
    id: sheet

    property MpvItem player
    property RoomClient room
    property bool onTop
    signal onTopToggled()
    signal shortcutsRequested()

    title: "Settings"
    onOpened: { nameField.text = room.savedName; serverField.text = room.customServer }
    onClosed: {
        if (nameField.text !== room.savedName)
            room.savedName = nameField.text
        if (serverField.text !== room.customServer)
            room.customServer = serverField.text
    }

    component Label: Text {
        color: Theme.dim
        font.family: Theme.font
        font.pixelSize: Theme.size
    }

    Row {
        width: parent.width
        spacing: 8
        Repeater {
            model: Theme.skins
            delegate: AbstractButton {
                id: swatch
                required property var modelData
                readonly property var look: modelData
                readonly property bool current: Theme.skin.id === look.id
                width: (parent.width - 32) / 5
                height: 72
                Accessible.name: look.name + " skin"
                onClicked: Theme.setSkin(look.id)
                background: null
                contentItem: Item {
                    // The skin's window in miniature: title strip, picture, controls.
                    Rectangle {
                        width: parent.width
                        height: 50
                        color: swatch.look.bg
                        Rectangle { width: parent.width; height: 8; color: swatch.look.title }
                        Rectangle {
                            readonly property bool twoRows: swatch.look.seek === "row"
                            y: parent.height - height
                            width: parent.width
                            height: twoRows ? 18 : 11
                            color: swatch.look.bar
                            Rectangle {
                                x: swatch.look.seek === "edge" ? 0 : swatch.look.seek === "row" ? 4 : 18
                                y: swatch.look.seek === "edge" ? 0 : 4
                                width: (parent.width - 2 * x) * 0.6
                                height: 2
                                color: swatch.look.accent
                            }
                            Row {
                                x: 4
                                y: parent.height - 6
                                spacing: 3
                                Repeater { model: swatch.look.seek === "inline" ? 2 : 4; Rectangle { width: 4; height: 3; color: swatch.look.text } }
                            }
                        }
                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: swatch.current ? -2 : 0
                            color: "transparent"
                            border.width: swatch.current ? 2 : 1
                            border.color: swatch.current ? Theme.accent : swatch.hovered || swatch.visualFocus ? Theme.text : Theme.line
                        }
                    }
                    Label {
                        y: 56
                        width: parent.width
                        horizontalAlignment: Text.AlignHCenter
                        text: swatch.look.name
                        color: swatch.current ? Theme.text : Theme.dim
                        font.pixelSize: Theme.small
                    }
                }
            }
        }
    }

    GridLayout {
        width: parent.width
        columns: 2
        columnSpacing: 12
        rowSpacing: 8
        Label { text: "Name in rooms" }
        TextInputField { id: nameField; Layout.fillWidth: true; maximumLength: 32; onAccepted: sheet.close() }
        Label { text: "Own room server" }
        TextInputField { id: serverField; Layout.fillWidth: true; placeholderText: "Not needed"; onAccepted: sheet.close() }
    }

    Column {
        width: parent.width
        ToggleRow {
            width: parent.width
            text: "Hardware decoding"
            hint: "Uses the graphics card. Turn it off if the picture glitches."
            on: sheet.player.hwdecEnabled
            onToggledByUser: sheet.player.hwdecEnabled = !sheet.player.hwdecEnabled
        }
        ToggleRow {
            width: parent.width
            text: "Keep window on top"
            on: sheet.onTop
            onToggledByUser: sheet.onTopToggled()
        }
    }

    RowLayout {
        width: parent.width
        PushButton { text: "Keyboard shortcuts"; onClicked: { sheet.close(); sheet.shortcutsRequested() } }
        Item { Layout.fillWidth: true }
        Label { text: "CouchSync " + Qt.application.version; font.pixelSize: Theme.small }
    }
}
