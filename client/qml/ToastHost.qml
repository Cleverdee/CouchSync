import QtQuick

// Short-lived messages ("Ali paused", chat while the panel is closed, errors).
Column {
    id: host

    property int nextId: 0

    // Messages with the same `key` replace each other (e.g. the volume while scrolling).
    function show(text, isError, key) {
        if (key) {
            for (let i = 0; i < toasts.count; ++i) {
                if (toasts.get(i).key === key) {
                    toasts.setProperty(i, "msg", text)
                    toasts.setProperty(i, "bump", toasts.get(i).bump + 1)
                    return
                }
            }
        }
        if (toasts.count >= 4)
            toasts.remove(0)
        toasts.append({ msg: text, isError: !!isError, key: key || "", bump: 0, uid: nextId++ })
    }
    function drop(uid) {
        for (let i = 0; i < toasts.count; ++i)
            if (toasts.get(i).uid === uid)
                return toasts.remove(i)
    }

    spacing: 4

    ListModel { id: toasts }

    Repeater {
        model: toasts

        delegate: Rectangle {
            id: toast
            required property string msg
            required property bool isError
            required property string key
            required property int bump
            required property int uid

            width: Math.min(label.implicitWidth, 460) + 20
            height: label.implicitHeight + 10
            color: isError ? Theme.bad : Theme.bar
            border.width: 1
            border.color: isError ? Theme.bad : Theme.line

            onBumpChanged: life.restart()

            Text {
                id: label
                anchors.centerIn: parent
                width: Math.min(implicitWidth, 460)
                wrapMode: Text.Wrap
                maximumLineCount: 3
                elide: Text.ElideRight
                text: toast.msg
                textFormat: Text.PlainText
                color: toast.isError ? "white" : Theme.text
                font.family: Theme.font
                font.pixelSize: Theme.size
            }

            Timer {
                id: life
                interval: toast.isError ? 7000 : toast.key !== "" ? 1200 : 3500
                running: true
                onTriggered: host.drop(toast.uid)
            }
        }
    }
}
