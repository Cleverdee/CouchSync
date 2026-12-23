import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import CouchSync

// Playback controls, docked under the picture. The skin decides where the seek bar goes.
Rectangle {
    id: bar

    property MpvItem player
    property SyncController sync
    property Library library
    property bool fullscreen
    readonly property bool busy: hover.hovered || seekBar.pressed || volumeBar.pressed
    readonly property bool loaded: player.hasMedia
    signal playRequested(string path)
    signal stopRequested()
    signal menuRequested(string kind)
    signal fullscreenRequested()

    function fmt(sec) {
        const s = Math.max(0, Math.floor(sec))
        const h = Math.floor(s / 3600), m = Math.floor((s % 3600) / 60), ss = s % 60
        const pad = n => (n < 10 ? "0" : "") + n
        return (h > 0 ? h + ":" + pad(m) : m) + ":" + pad(ss)
    }

    height: Theme.seek === "row" ? 66 : 42
    color: Theme.bar

    MouseArea { anchors.fill: parent } // clicks between buttons don't reach the video
    HoverHandler { id: hover }
    Rectangle { width: parent.width; height: 1; color: Theme.bevel ? "#ffffff" : Theme.line; visible: Theme.seek !== "edge" }

    ThinSlider {
        id: seekBar
        readonly property string mode: Theme.seek
        x: mode === "edge" ? 0 : mode === "row" ? 8 : slot.x + buttons.x
        y: mode === "edge" ? -height / 2 : mode === "row" ? 6 : (bar.height - height) / 2
        width: mode === "edge" ? bar.width : mode === "row" ? bar.width - 16 : slot.width
        z: 1
        from: 0
        to: Math.max(1, bar.player.duration)
        enabled: bar.loaded && bar.player.duration > 0
        label: bar.fmt
        onMoved: seekThrottle.running ? seekThrottle.pending = true : seekThrottle.go()
        onPressedChanged: if (!pressed && seekThrottle.pending) seekThrottle.go()

        // Dragging asks for a new frame at most 10 times a second.
        Timer {
            id: seekThrottle
            property bool pending: false
            interval: 100
            function go() { pending = false; bar.player.seek(seekBar.value); restart() }
            onTriggered: if (pending) go()
        }
        Binding {
            target: seekBar
            property: "value"
            value: bar.player.position
            when: !seekBar.pressed && !seekThrottle.running
            restoreMode: Binding.RestoreNone
        }
    }

    RowLayout {
        id: buttons
        x: 8
        width: parent.width - 16
        y: Theme.seek === "row" ? 28 : 1
        height: Theme.seek === "row" ? 34 : parent.height - 1
        spacing: Theme.framed ? 3 : 0

        IconButton {
            iconName: bar.player.paused || !bar.loaded ? "play" : "pause"
            implicitWidth: 38
            enabled: bar.loaded
            tip: bar.player.paused ? "Play (Space)" : "Pause (Space)"
            onClicked: bar.sync.togglePlay()
        }
        IconButton { iconName: "stop"; tip: "Stop"; enabled: bar.loaded; onClicked: bar.stopRequested() }
        IconButton {
            iconName: "previous"
            tip: "Previous file in folder"
            enabled: bar.loaded && bar.library.previousFile !== ""
            onClicked: bar.playRequested(bar.library.previousFile)
        }
        IconButton {
            iconName: "next"
            tip: bar.library.nextFile !== "" ? "Next: " + bar.library.titleOf(bar.library.nextFile) : "Next file in folder"
            enabled: bar.loaded && bar.library.nextFile !== ""
            onClicked: bar.playRequested(bar.library.nextFile)
        }
        IconButton { iconName: "back"; tip: "Back 10 seconds"; enabled: bar.loaded; onClicked: bar.player.seek(bar.player.position - 10) }
        IconButton { iconName: "forward"; tip: "Forward 10 seconds"; enabled: bar.loaded; onClicked: bar.player.seek(bar.player.position + 10) }

        Rectangle {
            Layout.leftMargin: 6
            Layout.preferredWidth: time.implicitWidth + (Theme.readout ? 20 : 8)
            Layout.preferredHeight: 26
            color: Theme.readout ? "#0b0b0b" : "transparent"
            border.width: Theme.readout ? 1 : 0
            border.color: Theme.line
            Text {
                id: time
                anchors.centerIn: parent
                text: bar.loaded ? bar.fmt(seekBar.pressed ? seekBar.value : bar.player.position) + " / " + bar.fmt(bar.player.duration)
                                 : Theme.readout ? "-:-- / -:--" : ""
                color: Theme.readout ? Theme.accent : Theme.text
                font.family: Theme.readout ? "Consolas" : Theme.font
                font.pixelSize: Theme.readout ? 16 : Theme.small
                font.features: { "tnum": 1 }
            }
        }

        Item { id: slot; Layout.fillWidth: true; Layout.leftMargin: 10; Layout.rightMargin: 10 } // the inline seek bar's place

        IconButton { iconName: "audio"; tip: "Audio"; enabled: bar.loaded; onClicked: bar.menuRequested("audio") }
        IconButton { iconName: "subtitles"; tip: "Subtitles"; enabled: bar.loaded; onClicked: bar.menuRequested("sub") }
        IconButton {
            iconName: bar.player.muted || bar.player.volume === 0 ? "muted" : "volume"
            tip: bar.player.muted ? "Unmute (M)" : "Mute (M)"
            onClicked: bar.player.toggleMute()
        }
        ThinSlider {
            id: volumeBar
            Layout.preferredWidth: 76
            Layout.leftMargin: 4
            Layout.rightMargin: 6
            from: 0
            to: 130
            label: v => Math.round(v) + "%"
            onMoved: {
                if (bar.player.muted)
                    bar.player.toggleMute()
                bar.player.setVolume(value)
            }
            Binding {
                target: volumeBar
                property: "value"
                value: bar.player.muted ? 0 : bar.player.volume
                when: !volumeBar.pressed
                restoreMode: Binding.RestoreNone
            }
        }
        IconButton {
            iconName: bar.fullscreen ? "windowed" : "fullscreen"
            tip: bar.fullscreen ? "Exit full screen (F)" : "Full screen (F)"
            onClicked: bar.fullscreenRequested()
        }
    }
}
