import QtQuick

Sheet {
    title: "Keyboard shortcuts"

    Column {
        width: parent.width
        spacing: 0
        Repeater {
            model: [
                ["Space", "Play or pause"], ["← →", "Back or forward 5 seconds"], ["↑ ↓", "Forward or back 1 minute"],
                ["F, double-click", "Full screen"], ["9 0, mouse wheel", "Volume"], ["M", "Mute"],
                ["J", "Next subtitle track"], ["Z  Shift+Z", "Subtitle delay"], ["#", "Next audio track"],
                ["S", "Save a screenshot"], ["[ ]", "Playback speed"], [", .", "Previous or next frame"],
                ["Ctrl+O", "Open a video"], ["Ctrl+D", "Show sync details"]
            ]
            delegate: Item {
                required property var modelData
                width: parent.width
                height: 24
                Text {
                    text: parent.modelData[0]
                    color: Theme.dim
                    font.family: Theme.font
                    font.pixelSize: Theme.size
                }
                Text {
                    x: 170
                    text: parent.modelData[1]
                    color: Theme.text
                    font.family: Theme.font
                    font.pixelSize: Theme.size
                }
            }
        }
    }
}
