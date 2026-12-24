import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import CouchSync

ApplicationWindow {
    id: root

    property string startupFile: ""
    // Command-line room automation (see main.cpp).
    property string cliServer: ""
    property string cliCreateName: ""
    property string cliJoinCode: ""
    property string cliJoinName: ""
    property string cliPassword: ""
    property bool logSync: false

    property bool panelOpen: false
    property int unread: 0 // chat messages since the panel was closed
    property bool showSync: false
    property bool onTop: false
    property bool wasMaximized: false
    property string ownCode: "" // the last room hosted here: don't offer to join it

    readonly property bool fullscreen: visibility === Window.FullScreen
    readonly property var subtitleExts: ["srt", "ass", "ssa", "vtt", "sub"]
    readonly property bool dialogOpen: trackMenu.opened || settingsSheet.opened || shortcutsSheet.opened || leaveSheet.opened || joinPopup.opened

    // Controls and cursor hide after 2.5 s without mouse movement while playing.
    property bool controlsShown: true
    readonly property bool canHide: mpv.playing && !dialogOpen && !bar.busy && !titleHover.hovered && !panelTab.hovered
    // In a window the bars are docked and always there; in full screen they slide over the picture.
    readonly property bool barVisible: !fullscreen || controlsShown || !canHide

    width: 1280
    height: 780
    minimumWidth: 860
    minimumHeight: 520
    visible: true
    color: "black"
    flags: Qt.Window | (onTop ? Qt.WindowStaysOnTopHint : 0)
    title: mpv.hasMedia ? library.titleOf(mpv.path) + " - CouchSync" : "CouchSync"

    palette {
        window: Theme.bg
        windowText: Theme.text
        base: Theme.surface
        text: Theme.text
        button: Theme.surface
        buttonText: Theme.text
        highlight: Theme.accent
        highlightedText: Theme.accentText
        mid: Theme.hover
        dark: Theme.dim
        light: Theme.hover
    }

    function toggleFullscreen() {
        if (fullscreen) {
            visibility = wasMaximized ? Window.Maximized : Window.Windowed
        } else {
            wasMaximized = visibility === Window.Maximized
            visibility = Window.FullScreen
        }
        poke()
    }

    function poke() {
        controlsShown = true
        hideTimer.restart()
    }

    function openFile(path) {
        library.finish()
        mpv.loadFile(path)
        keyRoot.forceActiveFocus()
    }

    function handleDrop(urls) {
        const isSub = u => subtitleExts.indexOf(u.toString().split(".").pop().toLowerCase()) >= 0
        const video = urls.find(u => !isSub(u))
        if (video !== undefined)
            openFile(video.toString())
        else
            urls.forEach(u => mpv.addSubtitle(u.toString()))
    }

    // One click: starts a room, or shows the panel of the one we're in.
    function roomButton() {
        if (roomClient.connected) {
            if (panelOpen)
                closePanel()
            else
                panelOpen = true
        } else if (roomClient.connecting) {
            roomClient.leave()
        } else {
            browser.errorText = ""
            roomClient.createRoom()
        }
    }

    function join(text) {
        browser.errorText = ""
        if (roomClient.joinRoom(text))
            joinPopup.close()
        else
            joinPopup.problem = "A room code looks like K7P2M-9QXRT"
    }

    // A copied invite makes joining a single click.
    function checkClipboard() {
        const code = roomClient.clipboardInvite()
        browser.invite = code !== ownCode ? code : ""
    }

    function copyInvite() {
        ownCode = roomClient.prettyCode
        browser.invite = ""
        roomClient.copyText(roomClient.inviteText)
        toastHost.show("Invite copied", false)
    }

    function toggleMaximized() {
        visibility = visibility === Window.Maximized ? Window.Windowed : Window.Maximized
    }

    function changeVolume(step) {
        mpv.setVolume(mpv.volume + step)
        poke()
    }

    function closePanel() {
        panelOpen = false
        keyRoot.forceActiveFocus() // not left in the hidden chat box
    }

    function stopPlayback() {
        library.finish()
        mpv.stop()
        if (fullscreen)
            toggleFullscreen()
    }

    onCanHideChanged: if (canHide) poke()
    onPanelOpenChanged: unread = 0
    onActiveChanged: if (active) checkClipboard()
    onClosing: {
        library.remember()
        mpv.saveWatchLater()
        roomClient.leave()
    }

    Component.onCompleted: {
        frame.install()
        if (cliCreateName !== "")
            roomClient.startWith(cliServer, cliCreateName, "", cliPassword)
        else if (cliJoinCode !== "")
            roomClient.startWith(cliServer, cliJoinName !== "" ? cliJoinName : "Guest", cliJoinCode, cliPassword)
        if (startupFile !== "")
            openFile(startupFile)
    }

    RoomClient { id: roomClient }
    Library { id: library; player: mpv }
    UpdateChecker { id: updates; Component.onCompleted: if (automatic) check() }

    SyncController {
        id: syncCtl
        player: mpv
        room: roomClient
        logSync: root.logSync
        onToast: text => toastHost.show(text, false)
    }

    Connections {
        target: roomClient
        function onJoined(again) {
            if (again)
                return
            browser.errorText = ""
            root.panelOpen = true
            roomPanel.clearChat()
            if (roomClient.isHost)
                root.copyInvite()
        }
        function onLeft() {
            root.panelOpen = false
            roomPanel.clearChat()
            keyRoot.forceActiveFocus()
        }
        function onErrorOccurred(code, message) {
            browser.errorText = message
            if (mpv.hasMedia || code === "disconnected" || code === "room_closed")
                toastHost.show(message, true)
        }
        function onChatReceived(name, text, mine) {
            roomPanel.addChat(name, text, mine)
            if (!mine && !root.panelOpen) {
                root.unread++
                toastHost.show(name + ": " + text, false)
            }
        }
    }

    Connections {
        target: mpv
        property bool ready: false // skip the initial property values
        function onVolumeChanged() { if (ready && !bar.busy) toastHost.show("Volume " + Math.round(mpv.volume) + "%", false, "volume"); ready = true }
        function onMutedChanged() { if (ready) toastHost.show(mpv.muted ? "Muted" : "Sound on", false, "volume") }
        function onLoadFailed() { toastHost.show("Couldn't play that file", true) }
    }

    Timer {
        id: hideTimer
        interval: 2500
        running: true
        onTriggered: root.controlsShown = false
    }

    FileDialog {
        id: openDialog
        title: "Open a video"
        nameFilters: ["Media files (*.mkv *.mp4 *.m4v *.avi *.webm *.mov *.wmv *.flv *.ts *.m2ts *.mpg *.mpeg *.ogv *.mp3 *.flac *.m4a *.ogg *.opus *.wav)",
                      "All files (*)"]
        onAccepted: root.openFile(selectedFile.toString())
    }

    FileDialog {
        id: subDialog
        title: "Add a subtitle file"
        nameFilters: ["Subtitles (*.srt *.ass *.ssa *.vtt *.sub)", "All files (*)"]
        onAccepted: mpv.addSubtitle(selectedFile.toString())
    }

    Shortcut { sequence: "Ctrl+D"; onActivated: root.showSync = !root.showSync }
    Shortcut { sequence: "Ctrl+O"; onActivated: if (!root.dialogOpen) openDialog.open() }

    // Everything except the keys below goes to mpv's own bindings.
    Item {
        id: keyRoot
        anchors.fill: parent
        focus: true

        Keys.onPressed: event => {
            // Text fields and dialogs keep their own keys.
            if (!keyRoot.activeFocus || root.dialogOpen || openDialog.visible || subDialog.visible)
                return
            const plain = !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier))
            root.poke()
            event.accepted = true
            if (event.key === Qt.Key_F && plain)
                root.toggleFullscreen()
            else if (event.key === Qt.Key_Escape)
                root.fullscreen && root.toggleFullscreen()
            else if (plain && (event.key === Qt.Key_Up || event.key === Qt.Key_Down))
                root.changeVolume(event.key === Qt.Key_Up ? 5 : -5)
            else if (event.key === Qt.Key_F1)
                shortcutsSheet.open()
            else if (mpv.hasMedia && plain && (event.key === Qt.Key_Space || event.key === Qt.Key_P))
                syncCtl.togglePlay()
            else
                event.accepted = mpv.hasMedia && mpv.sendKey(event.key, event.modifiers, event.text)
        }

        Item {
            id: videoArea
            anchors.fill: parent
            anchors.topMargin: root.fullscreen ? 0 : titleBar.height
            anchors.bottomMargin: root.fullscreen ? 0 : bar.height
            anchors.rightMargin: roomPanel.width

            MpvItem {
                id: mpv
                anchors.fill: parent
                onShutdown: root.close()
            }

            MouseArea {
                anchors.fill: parent
                enabled: mpv.hasMedia
                hoverEnabled: true
                cursorShape: root.barVisible ? Qt.ArrowCursor : Qt.BlankCursor
                onPressed: keyRoot.forceActiveFocus()
                onPositionChanged: root.poke()
                onClicked: root.poke()
                onDoubleClicked: root.toggleFullscreen()
                onWheel: wheel => root.changeVolume(wheel.angleDelta.y > 0 ? 5 : -5)
            }

            LibraryView {
                id: browser
                anchors.fill: parent
                visible: !mpv.hasMedia
                room: roomClient
                library: library
                updates: updates
                onOpenRequested: openDialog.open()
                onPlayRequested: path => root.openFile(path)
                onJoinRequested: code => root.join(code)
                onCopyRequested: root.copyInvite()
            }

            DropArea {
                id: drop
                anchors.fill: parent
                onDropped: drop => root.handleDrop(drop.urls)
                Rectangle {
                    anchors.fill: parent
                    visible: drop.containsDrag
                    color: Qt.alpha(Theme.bg, 0.85)
                    border.width: 2
                    border.color: Theme.accent
                    Text {
                        anchors.centerIn: parent
                        text: "Drop to play"
                        color: Theme.text
                        font.family: Theme.font
                        font.pixelSize: 18
                    }
                }
            }

            // ---- overlays ----
            Text {
                anchors.centerIn: parent
                visible: syncCtl.countdown > 0 && roomClient.connected && mpv.hasMedia
                text: syncCtl.countdown
                color: "white"
                font.family: Theme.font
                font.pixelSize: 120
                style: Text.Outline
                styleColor: "#99000000"
            }

            // Short dropouts sort themselves out while the film plays on: only speak up when one lasts.
            Timer {
                id: offline
                property bool lasting: false
                readonly property bool lost: roomClient.connected && !roomClient.online
                interval: 6000
                onLostChanged: { lasting = false; running = lost }
                onTriggered: lasting = true
            }

            // Why nothing is moving.
            Rectangle {
                id: holdup
                readonly property string message: !roomClient.connected ? ""
                    : offline.lasting ? "Connection lost. Getting you back in…"
                    : roomClient.autoPaused && roomClient.waitingNames.length > 0 ? "Waiting for " + roomClient.waitingNames.join(", ")
                    : ""
                visible: message !== ""
                anchors.centerIn: parent
                width: holdupText.implicitWidth + 32
                height: 36
                color: Theme.bar
                border.color: Theme.line
                Text {
                    id: holdupText
                    anchors.centerIn: parent
                    text: holdup.message
                    textFormat: Text.PlainText
                    color: Theme.text
                    font.family: Theme.font
                    font.pixelSize: Theme.size
                }
            }

            Column {
                x: 12
                y: root.fullscreen && root.barVisible ? titleBar.height + 12 : 12
                spacing: 4
                Rectangle {
                    visible: root.showSync || syncCtl.mediaWarning !== ""
                    width: syncText.implicitWidth + 20
                    height: syncText.implicitHeight + 10
                    color: Theme.bar
                    border.color: Theme.line
                    Text {
                        id: syncText
                        anchors.centerIn: parent
                        color: syncCtl.mediaWarning !== "" ? Theme.wait : Theme.text
                        font.pixelSize: Theme.small
                        font.family: Theme.font
                        text: syncCtl.mediaWarning
                              + (syncCtl.mediaWarning !== "" && root.showSync ? "\n" : "")
                              + (!root.showSync ? "" : !roomClient.connected ? "Not in a room"
                                 : "Drift " + syncCtl.driftMs.toFixed(0) + " ms, ping " + roomClient.rttMs.toFixed(0) + " ms")
                    }
                }
                ToastHost { id: toastHost }
            }

            // Brings the closed room panel back. Hides with the controls, unless there are new messages.
            IconButton {
                id: panelTab
                visible: roomClient.connected && !root.panelOpen && (root.controlsShown || !root.canHide || root.unread > 0)
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                width: 36
                height: 52
                iconName: "panel-open"
                iconSize: 20
                tip: "Show the room and chat"
                onClicked: root.roomButton()
                background: Bevel {
                    outlined: true
                    sunken: panelTab.down
                    color: panelTab.hovered ? Theme.hover : Theme.bar
                }
                Rectangle {
                    visible: root.unread > 0
                    x: -8
                    y: -8
                    width: Math.max(18, unreadText.implicitWidth + 10)
                    height: 18
                    radius: Theme.radius > 0 ? 9 : 0
                    color: Theme.accent
                    Text {
                        id: unreadText
                        anchors.centerIn: parent
                        text: root.unread > 99 ? "99+" : root.unread
                        color: Theme.accentText
                        font.family: Theme.font
                        font.pixelSize: 11
                    }
                }
            }
        }
    }

    PlayerBar {
        id: bar
        player: mpv
        sync: syncCtl
        library: library
        fullscreen: root.fullscreen
        width: root.fullscreen ? parent.width - roomPanel.width : parent.width
        y: parent.height - (root.barVisible ? height : 0)
        visible: y < parent.height
        Behavior on y { enabled: root.fullscreen; NumberAnimation { duration: 120 } }
        onPlayRequested: path => root.openFile(path)
        onStopRequested: root.stopPlayback()
        onMenuRequested: kind => trackMenu.openFor(kind)
        onFullscreenRequested: root.toggleFullscreen()
    }

    TitleBar {
        id: titleBar
        width: root.fullscreen ? parent.width - roomPanel.width : parent.width
        y: root.barVisible ? 0 : -height
        visible: y > -height
        Behavior on y { enabled: root.fullscreen; NumberAnimation { duration: 120 } }
        room: roomClient
        caption: mpv.hasMedia ? library.titleOf(mpv.path) : "CouchSync"
        captionButtons: frame.active
        panelOpen: root.panelOpen
        maximized: root.visibility === Window.Maximized
        maxHovered: frame.maximizeHovered
        maxPressed: frame.maximizePressed
        onOpenRequested: openDialog.open()
        onRoomRequested: root.roomButton()
        onJoinRequested: joinPopup.open()
        onSettingsRequested: settingsSheet.open()
        onMinimizeRequested: root.showMinimized()
        onMaximizeRequested: root.fullscreen ? root.toggleFullscreen() : root.toggleMaximized()
        onCloseRequested: root.close()
        HoverHandler { id: titleHover }
    }

    WindowFrame {
        id: frame
        window: root
        titleBar: titleBar
        maximizeButton: titleBar.maximizeButton
        controls: titleBar.controls
        borderColor: Theme.bevel ? Theme.bar : Theme.line
        square: Theme.radius === 0
        onMaximizeClicked: root.toggleMaximized()
    }

    TrackMenu {
        id: trackMenu
        player: mpv
        speedAllowed: !roomClient.connected
        x: bar.x + bar.width - width - 8
        y: bar.y - height - 8
        onLoadSubtitleRequested: subDialog.open()
        onClosed: keyRoot.forceActiveFocus()
    }

    Popup {
        id: joinPopup
        property string problem
        x: 90
        y: titleBar.height
        width: 300
        padding: 12
        focus: true
        background: Bevel { outlined: true; radius: 0; color: Theme.bar }
        onOpened: {
            problem = ""
            codeField.text = browser.invite
            codeField.forceActiveFocus()
        }
        onClosed: keyRoot.forceActiveFocus()
        contentItem: Column {
            spacing: 8
            RowLayout {
                width: parent.width
                spacing: 6
                TextInputField { id: codeField; Layout.fillWidth: true; placeholderText: "Room code"; onAccepted: root.join(text) }
                PushButton { text: "Join"; primary: true; enabled: codeField.text !== ""; onClicked: root.join(codeField.text) }
            }
            Text {
                visible: joinPopup.problem !== ""
                text: joinPopup.problem
                color: Theme.wait
                font.family: Theme.font
                font.pixelSize: Theme.small
            }
        }
    }

    RoomPanel {
        id: roomPanel
        room: roomClient
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.topMargin: root.fullscreen ? 0 : titleBar.height
        anchors.bottomMargin: root.fullscreen ? 0 : bar.height
        width: root.panelOpen && roomClient.connected ? openWidth : 0
        visible: width > 0
        onLeaveRequested: roomClient.isHost && roomClient.members.length > 1 ? leaveSheet.open() : roomClient.leave()
        onReleaseFocus: keyRoot.forceActiveFocus()
        onCloseRequested: root.closePanel()
        onVolumeKey: step => root.changeVolume(step)
        onCopyRequested: root.copyInvite()
    }

    SettingsSheet {
        id: settingsSheet
        player: mpv
        room: roomClient
        updates: updates
        onTop: root.onTop
        onOnTopToggled: root.onTop = !root.onTop
        onShortcutsRequested: shortcutsSheet.open()
        onAboutToHide: keyRoot.forceActiveFocus()
    }
    ShortcutsSheet { id: shortcutsSheet; onAboutToHide: keyRoot.forceActiveFocus() }

    Sheet {
        id: leaveSheet
        title: "Close the room?"
        onAboutToHide: keyRoot.forceActiveFocus()
        Text {
            width: parent.width
            text: "The room runs on your computer, so everyone else drops out when you leave."
            color: Theme.dim
            font.family: Theme.font
            font.pixelSize: Theme.size
            wrapMode: Text.Wrap
        }
        Row {
            spacing: 10
            PushButton { text: "Close room"; primary: true; onClicked: { leaveSheet.close(); roomClient.leave() } }
            PushButton { text: "Stay"; onClicked: leaveSheet.close() }
        }
    }

    // Never leave the window without a key target (e.g. after a dialog closes).
    onActiveFocusItemChanged: if (!activeFocusItem) keyRoot.forceActiveFocus()
}
