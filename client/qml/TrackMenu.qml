import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import CouchSync

// Audio or subtitle track picker. Subtitles also get size, timing and loading from a file.
Popup {
    id: menu

    property string kind: "audio" // "audio" | "sub"
    property MpvItem player
    property bool speedAllowed: true // a room dictates the speed
    signal loadSubtitleRequested()

    readonly property var entries: {
        const list = player.tracks.filter(t => t.type === kind)
        return kind === "sub" ? [{ id: 0, label: "Off", selected: !list.some(t => t.selected) }].concat(list) : list
    }

    function openFor(k) {
        kind = k
        open()
    }

    width: 300
    padding: 6
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    background: Bevel { outlined: true; radius: 0; color: Theme.bar }

    component Label: Text {
        color: Theme.dim
        font.family: Theme.font
        font.pixelSize: Theme.size
    }

    // "Size  -  100%  +"
    component Stepper: RowLayout {
        id: stepper
        property string label
        property string value
        property bool changed
        signal less()
        signal more()
        signal reset()
        width: menu.availableWidth
        spacing: 2
        Label { text: stepper.label; leftPadding: 8; Layout.fillWidth: true }
        PushButton { text: "−"; implicitWidth: 26; implicitHeight: 24; Accessible.name: stepper.label + " less"; onClicked: stepper.less() }
        AbstractButton {
            Layout.preferredWidth: 60
            Layout.preferredHeight: 24
            focusPolicy: Qt.NoFocus
            enabled: stepper.changed
            onClicked: stepper.reset()
            contentItem: Text {
                text: parent.hovered && stepper.changed ? "Reset" : stepper.value
                color: Theme.text
                font.family: Theme.font
                font.pixelSize: Theme.size
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
        }
        PushButton { text: "+"; implicitWidth: 26; implicitHeight: 24; Accessible.name: stepper.label + " more"; onClicked: stepper.more() }
    }

    contentItem: Column {
        spacing: 2

        Label { visible: menu.entries.length === 0; text: "This file has no audio"; leftPadding: 8; bottomPadding: 8 }

        ListView {
            width: menu.availableWidth
            height: Math.min(contentHeight, 228)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: menu.entries
            ScrollBar.vertical: ScrollBar { }

            delegate: AbstractButton {
                id: entry
                required property var modelData
                width: ListView.view.width
                height: 28
                focusPolicy: Qt.NoFocus
                onClicked: menu.kind === "audio" ? menu.player.setAudioTrack(modelData.id) : menu.player.setSubTrack(modelData.id)
                background: Rectangle { color: entry.hovered ? (Theme.bevel ? Theme.accent : Theme.hover) : "transparent" }
                contentItem: RowLayout {
                    spacing: 6
                    Icon {
                        Layout.leftMargin: 6
                        opacity: entry.modelData.selected ? 1 : 0
                        name: "check"
                        size: 14
                        stroke: 2.4
                        color: Theme.bevel && entry.hovered ? Theme.accentText : Theme.text
                    }
                    Text {
                        Layout.fillWidth: true
                        text: entry.modelData.label
                        textFormat: Text.PlainText
                        color: Theme.bevel && entry.hovered ? Theme.accentText : Theme.text
                        font.family: Theme.font
                        font.pixelSize: Theme.size
                        elide: Text.ElideRight
                    }
                }
            }
        }

        Rectangle { width: menu.availableWidth; height: 1; color: Theme.line }
        Item { width: 1; height: 4 }

        Stepper {
            visible: menu.kind === "sub"
            label: "Size"
            value: Math.round(menu.player.subScale * 100) + "%"
            changed: Math.abs(menu.player.subScale - 1) > 0.01
            onLess: menu.player.setSubScale(menu.player.subScale - 0.1)
            onMore: menu.player.setSubScale(menu.player.subScale + 0.1)
            onReset: menu.player.setSubScale(1)
        }
        Stepper {
            visible: menu.kind === "sub"
            label: "Delay"
            value: (menu.player.subDelay > 0 ? "+" : "") + menu.player.subDelay.toFixed(1) + " s"
            changed: menu.player.subDelay !== 0
            onLess: menu.player.adjustSubDelay(-0.1)
            onMore: menu.player.adjustSubDelay(0.1)
            onReset: menu.player.resetSubDelay()
        }
        PushButton {
            visible: menu.kind === "sub"
            width: menu.availableWidth
            text: "Add a subtitle file"
            onClicked: { menu.close(); menu.loadSubtitleRequested() }
        }
        Stepper {
            visible: menu.kind === "audio" && menu.speedAllowed
            label: "Playback speed"
            value: menu.player.speed.toFixed(2).replace(/0$/, "") + "×"
            changed: Math.abs(menu.player.speed - 1) > 0.01
            onLess: menu.player.setSpeed(Math.max(0.25, menu.player.speed - 0.25))
            onMore: menu.player.setSpeed(Math.min(3, menu.player.speed + 0.25))
            onReset: menu.player.setSpeed(1)
        }
        Label {
            visible: menu.kind === "audio" && !menu.speedAllowed
            text: "Everyone in a room watches at normal speed"
            leftPadding: 8
            bottomPadding: 6
            font.pixelSize: Theme.small
        }
    }
}
