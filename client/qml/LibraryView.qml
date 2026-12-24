import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import CouchSync

// Home: what you watched last, ready to resume, and everything before it. Plus one status line
// about the room.
Rectangle {
    id: view

    property RoomClient room
    property Library library
    property UpdateChecker updates
    property string errorText
    property string invite // found in the clipboard
    signal openRequested()
    signal playRequested(string path)
    signal joinRequested(string code)
    signal copyRequested()

    readonly property string movie: room.media.title || ""

    color: Theme.bg

    component Label: Text {
        color: Theme.text
        font.family: Theme.font
        font.pixelSize: Theme.size
        textFormat: Text.PlainText
        elide: Text.ElideRight
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // ---- status line: only there when it has something to say ----
        Rectangle {
            id: strip
            readonly property bool update: view.updates.offer && view.errorText === "" && view.invite === ""
                                           && !view.room.connected && !view.room.connecting
            readonly property string message: view.errorText !== "" ? view.errorText
                : view.room.connecting ? "Connecting…"
                : view.room.connected ? (view.movie !== "" ? "The room is watching " + view.library.titleOf(view.movie) + ". Open your copy to join in."
                                       : view.room.isHost ? "Room " + view.room.prettyCode + " is open and the invite is copied. Send it to your friends, then pick a video."
                                       : "You're in. The host hasn't picked a video yet.")
                : view.invite !== "" ? "Invite found in your clipboard: " + view.invite
                : view.updates.offer ? "CouchSync " + view.updates.version + " is out."
                : ""
            visible: message !== ""
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            color: Theme.bar
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 8
                spacing: 8
                Label {
                    Layout.fillWidth: true
                    text: strip.message
                    color: view.errorText !== "" ? Theme.wait : Theme.text
                }
                PushButton {
                    visible: view.room.connected && view.room.isHost && view.movie === ""
                    text: "Copy invite"
                    onClicked: view.copyRequested()
                }
                PushButton {
                    visible: view.room.connected
                    primary: true
                    text: view.movie !== "" ? "Open my copy" : "Open video"
                    onClicked: view.openRequested()
                }
                PushButton {
                    visible: !view.room.connected && !view.room.connecting && view.invite !== "" && view.errorText === ""
                    primary: true
                    text: "Join"
                    onClicked: view.joinRequested(view.invite)
                }
                PushButton {
                    visible: strip.update
                    text: "Download"
                    onClicked: view.updates.openDownloadPage()
                }
                IconButton {
                    visible: view.errorText !== "" || strip.update
                    framed: false
                    iconName: "close"
                    tip: strip.update ? "Skip this version" : "Dismiss"
                    onClicked: strip.update ? view.updates.dismiss() : view.errorText = ""
                }
            }
            Rectangle { y: parent.height - 1; width: parent.width; height: 1; color: Theme.line }
        }

        GridView {
            id: grid
            readonly property int columns: Math.max(2, Math.floor((width - 2 * pad + gap) / 250))
            readonly property int gap: 16
            readonly property int pad: 28

            Layout.fillWidth: true
            Layout.fillHeight: true
            leftMargin: pad
            rightMargin: pad - gap
            bottomMargin: 16
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            cellWidth: Math.floor((width - 2 * pad + gap) / columns)
            cellHeight: (cellWidth - gap) * 9 / 16 + 58
            model: rest
            header: hero
            ScrollBar.vertical: ScrollBar { }

            add: Transition { NumberAnimation { properties: "opacity"; from: 0; to: 1; duration: 200 } }
            remove: Transition {
                NumberAnimation { property: "opacity"; to: 0; duration: 140 }
                NumberAnimation { property: "scale"; to: 0.92; duration: 140 }
            }
            displaced: Transition {
                NumberAnimation { properties: "x,y"; duration: 260; easing.type: Easing.OutCubic }
                NumberAnimation { properties: "opacity,scale"; to: 1; duration: 100 }
            }

            delegate: AbstractButton {
                id: card
                required property int index
                required property string path
                required property string title
                required property string still
                required property real position
                required property real duration

                width: grid.cellWidth - grid.gap
                height: grid.cellHeight - 14
                focusPolicy: Qt.TabFocus
                Accessible.name: "Play " + title
                onClicked: view.playRequested(path)
                Keys.onReturnPressed: clicked()

                // Cards come in one after the other when the home screen opens.
                property real shown: 0
                opacity: shown
                transform: Translate { y: (1 - card.shown) * 14 }
                SequentialAnimation {
                    id: entrance
                    PropertyAction { target: card; property: "shown"; value: 0 }
                    PauseAnimation { duration: 80 + Math.min(card.index, 10) * 35 }
                    NumberAnimation { target: card; property: "shown"; to: 1; duration: 240; easing.type: Easing.OutCubic }
                }
                Component.onCompleted: view.visible && view.opening ? entrance.start() : shown = 1
                Connections { target: view; function onOpened() { entrance.restart() } }

                background: null
                contentItem: Item {
                    Still {
                        id: picture
                        width: parent.width
                        height: width * 9 / 16
                        source: card.still
                        hot: card.hovered || card.visualFocus
                        progress: view.progressOf(card.position, card.duration)
                    }
                    Label { id: name; anchors.top: picture.bottom; anchors.topMargin: 7; width: parent.width; text: card.title }
                    Label {
                        anchors.top: name.bottom
                        anchors.topMargin: 1
                        text: view.leftText(card.position, card.duration)
                        color: Theme.dim
                        font.pixelSize: Theme.small
                    }
                }
                RemoveButton { visible: card.hovered || hovered; onClicked: view.library.forget(card.path) }
            }
        }
    }

    // ---- the last thing you watched ----
    Component {
        id: hero
        Item {
            id: top
            readonly property bool wide: grid.width > 780
            readonly property var item: view.latest
            width: grid.width - 2 * grid.pad
            height: item ? stage.height + (rest.count > 0 ? 84 : 48) : 0
            onHeightChanged: if (grid.contentY <= grid.originY + 60) Qt.callLater(grid.positionViewAtBeginning)
            visible: !!item

            property real shown: 1
            NumberAnimation { id: enter; target: top; property: "shown"; from: 0; to: 1; duration: 320; easing.type: Easing.OutCubic }
            Connections { target: view; function onOpened() { enter.restart() } }

            AbstractButton {
                id: stage
                y: 28
                width: Math.min(parent.width * (top.wide ? 0.58 : 0.5), (grid.height - 150) * 16 / 9, 900)
                height: width * 9 / 16
                opacity: top.shown
                focusPolicy: Qt.NoFocus
                Accessible.name: "Resume " + (top.item ? top.item.title : "")
                onClicked: view.playRequested(top.item.path)
                background: null
                contentItem: Still {
                    source: top.item?.still ?? ""
                    hot: stage.hovered
                    alive: true
                    progress: top.item ? view.progressOf(top.item.position, top.item.duration) : 0
                }
            }
            Column {
                x: stage.width + 32 + (1 - top.shown) * 24
                anchors.verticalCenter: stage.verticalCenter
                width: parent.width - stage.width - 32
                opacity: top.shown
                spacing: 6
                Label { text: "Continue watching"; color: Theme.dim }
                Label {
                    width: parent.width
                    text: top.item ? top.item.title : ""
                    font.pixelSize: top.wide ? 26 : 20
                    font.weight: Font.DemiBold
                    wrapMode: Text.Wrap
                    maximumLineCount: 3
                }
                Label { text: top.item ? view.leftText(top.item.position, top.item.duration) : ""; color: Theme.dim }
                Item { width: 1; height: 8 }
                Row {
                    spacing: 8
                    PushButton {
                        primary: true
                        implicitHeight: 34
                        iconName: "play"
                        text: top.item && view.progressOf(top.item.position, top.item.duration) > 0.97 ? "Watch again" : "Resume"
                        onClicked: view.playRequested(top.item.path)
                    }
                    PushButton { implicitHeight: 34; text: "Remove"; onClicked: view.library.forget(top.item.path) }
                }
            }
            Label { visible: rest.count > 0; y: parent.height - 32; text: "Earlier"; color: Theme.dim; opacity: top.shown }
        }
    }

    component RemoveButton: AbstractButton {
        id: remove
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: 6
        width: 26
        height: 26
        focusPolicy: Qt.NoFocus
        Accessible.name: "Remove from the list"
        background: Rectangle { color: remove.hovered ? "#e6000000" : "#99000000" }
        contentItem: Item { Icon { anchors.centerIn: parent; name: "close"; size: 14; color: "#ffffff" } }
    }

    // A frame from the film with its progress along the bottom.
    component Still: Rectangle {
        id: frame
        property string source
        property bool hot
        property bool alive: false // drifts slowly, so the big one doesn't sit there like a screenshot
        property real progress
        color: Theme.dark ? "#0c0c0c" : "#2a2a2a"
        clip: true

        Icon { anchors.centerIn: parent; visible: image.status !== Image.Ready; name: "play"; size: 30; color: "#8c8c8c" }
        Image {
            id: image
            anchors.fill: parent
            source: frame.source
            sourceSize.width: frame.alive ? 1200 : 520
            asynchronous: true
            cache: false
            fillMode: Image.PreserveAspectCrop
            opacity: status === Image.Ready ? 1 : 0
            scale: (frame.hot && !frame.alive ? 1.05 : 1) + drift
            property real drift: 0
            Behavior on opacity { NumberAnimation { duration: 250 } }
            Behavior on scale { enabled: !frame.alive; NumberAnimation { duration: 250; easing.type: Easing.OutCubic } }
            SequentialAnimation on drift {
                running: frame.alive && view.visible && view.Window.active
                loops: Animation.Infinite
                NumberAnimation { to: 0.06; duration: 14000; easing.type: Easing.InOutSine }
                NumberAnimation { to: 0; duration: 14000; easing.type: Easing.InOutSine }
            }
        }
        Rectangle {
            anchors.fill: parent
            color: "#80000000"
            opacity: frame.hot ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 140 } }
            Icon { anchors.centerIn: parent; name: "play"; size: frame.alive ? 52 : 34; color: "#ffffff" }
        }
        Rectangle {
            visible: frame.progress > 0.005
            y: parent.height - height
            width: parent.width
            height: 4
            color: "#99000000"
            Rectangle { width: parent.width * frame.progress; height: parent.height; color: Theme.bevel ? "#5b8def" : Theme.accent }
        }
    }

    Label {
        visible: !view.latest
        anchors.centerIn: parent
        text: "Drop a video here or press Ctrl+O"
        color: Theme.dim
    }

    // ---- data ----
    readonly property var latest: library.recent.length > 0 ? library.recent[0] : null
    property bool opening: true
    signal opened()
    onVisibleChanged: if (visible) opened()

    function progressOf(position, duration) { return duration > 0 ? Math.min(1, position / duration) : 0 }
    function leftText(position, duration) {
        const p = progressOf(position, duration)
        if (p > 0.97)
            return "Watched"
        const min = Math.max(1, Math.round((duration - position) / 60))
        const left = min >= 60 ? Math.floor(min / 60) + " h " + (min % 60) + " min" : min + " min"
        return p > 0.005 ? left + " left" : duration > 0 ? left : ""
    }

    // Everything but the latest, kept in a real model so removals and reordering can animate.
    ListModel { id: rest }
    function syncModel() {
        const want = library.recent.slice(1)
        for (let i = rest.count - 1; i >= 0; --i)
            if (!want.some(w => w.path === rest.get(i).path))
                rest.remove(i)
        want.forEach((w, i) => {
            const row = { path: w.path, title: w.title, still: w.still || "", position: w.position || 0, duration: w.duration || 0 }
            let at = -1
            for (let k = i; k < rest.count && at < 0; ++k)
                if (rest.get(k).path === w.path)
                    at = k
            if (at < 0) {
                rest.insert(i, row)
            } else {
                if (at !== i)
                    rest.move(at, i, 1)
                rest.set(i, row)
            }
        })
    }
    Connections { target: view.library; function onRecentChanged() { view.syncModel() } }
    Component.onCompleted: syncModel()
    Timer { running: true; interval: 700; onTriggered: view.opening = false }
}
