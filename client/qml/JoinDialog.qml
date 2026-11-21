import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtCore

// "Watch together": create a room or join one by code / invite link.
Popup {
    id: dlg

    property var client            // RoomClient
    property bool joining: false   // false = create, true = join
    property string errorText: ""
    property string overrideServer: ""   // --server URL from the command line
    // Presets from servers.json; falls back to the local server if the file can't be read.
    property var presets: {
        const l = loadPresets()
        return l.length > 0 ? l : [{ name: "This PC (local)", url: "ws://localhost:8787/ws" }]
    }
    readonly property bool customSelected: serverBox.currentIndex === presets.length

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: 400
    padding: 16
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    function go() {
        const name = nameField.text.trim()
        if (name === "") {
            errorText = "Enter your name"
            nameField.forceActiveFocus()
            return
        }
        if (joining && codeField.text.trim() === "") {
            errorText = "Enter the room code"
            codeField.forceActiveFocus()
            return
        }
        const res = normalizeServer(customSelected ? serverField.text : presets[serverBox.currentIndex].url)
        if (res.error) {
            errorText = res.error
            if (customSelected)
                serverField.forceActiveFocus()
            return
        }
        errorText = ""
        if (customSelected) {
            serverField.text = res.url          // show the converted address
            prefs.serverCustom = res.url
        }
        client.savedName = name
        client.savedServer = res.url
        if (joining)
            client.joinRoom(res.url, name, codeField.text, passField.text)
        else
            client.createRoom(res.url, name, passField.text)
    }

    // Returns {url} or {error}. https:// -> wss://, http:// -> ws://, empty path -> /ws.
    function normalizeServer(raw) {
        const hint = "Use the full address, e.g. wss://example.trycloudflare.com/ws"
        const m = /^(wss?|https?):\/\/([^\s]*)$/i.exec(raw.trim())
        if (!m)
            return { error: hint }
        const scheme = m[1].toLowerCase().replace("http", "ws")
        const rest = m[2]
        const hostEnd = rest.search(/[\/?#]/)
        const authority = hostEnd < 0 ? rest : rest.substring(0, hostEnd)
        let path = hostEnd < 0 ? "" : rest.substring(hostEnd)
        const host = authority.substring(authority.lastIndexOf("@") + 1).replace(/:\d*$/, "")
        if (host === "")
            return { error: hint }
        if (path === "" || path === "/" || path[0] === "?" || path[0] === "#")
            path = "/ws" + (path === "/" ? "" : path)
        return { url: scheme + "://" + authority + path }
    }

    // Select a preset if `url` matches one, else Custom with that URL.
    function selectServer(url) {
        const u = url.trim()
        for (let i = 0; i < presets.length; ++i) {
            if (presets[i].url === u) {
                serverBox.currentIndex = i
                return
            }
        }
        serverBox.currentIndex = presets.length
        serverField.text = u
    }

    function loadPresets() {
        try {
            const xhr = new XMLHttpRequest()
            xhr.open("GET", Qt.resolvedUrl("servers.json"), false)
            xhr.send()
            const list = JSON.parse(xhr.responseText).servers
            return list.filter(s => s && s.name && s.url)
        } catch (e) {
            return []
        }
    }

    Settings {
        id: prefs
        category: "room"
        property string serverCustom: ""    // last custom URL (room/serverCustom); room/server holds the last used URL
    }

    onAboutToShow: {
        errorText = ""
        nameField.text = client.savedName
        serverField.text = prefs.serverCustom
        selectServer(overrideServer !== "" ? overrideServer : client.savedServer)
        passField.text = ""
    }
    onOpened: (nameField.text === "" ? nameField : (joining ? codeField : nameField)).forceActiveFocus()

    background: Rectangle {
        color: Theme.bg
        radius: Theme.radius
        border.color: Theme.hover
    }

    contentItem: ColumnLayout {
        spacing: 10

        Text {
            text: "Watch together"
            color: Theme.text
            font.pixelSize: 16
            font.bold: true
        }

        Text { text: "Your name"; color: Theme.textDim; font.pixelSize: 12 }
        FlatField {
            id: nameField
            Layout.fillWidth: true
            placeholderText: "Name"
            maximumLength: 32
            onAccepted: dlg.go()
        }

        Text { text: "Server"; color: Theme.textDim; font.pixelSize: 12 }
        ComboBox {
            id: serverBox
            Layout.fillWidth: true
            implicitHeight: 30
            model: dlg.presets.map(p => p.name + " — " + p.url).concat(["Custom…"])
            font.pixelSize: Theme.fontSize
            onActivated: if (dlg.customSelected) serverField.forceActiveFocus()

            contentItem: Text {
                leftPadding: 8
                rightPadding: serverBox.indicator.width + 8
                text: serverBox.displayText
                font: serverBox.font
                color: Theme.text
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
            indicator: Text {
                x: serverBox.width - width - 8
                y: (serverBox.height - height) / 2
                text: "▾"
                color: Theme.textDim
                font.pixelSize: 14
            }
            background: Rectangle {
                radius: Theme.radius
                color: Theme.surface
                border.width: 1
                border.color: serverBox.activeFocus || serverBox.popup.visible ? Theme.accent : "transparent"
            }
            delegate: ItemDelegate {
                width: serverBox.width
                height: 28
                highlighted: serverBox.highlightedIndex === index
                contentItem: Text {
                    text: modelData
                    color: Theme.text
                    font: serverBox.font
                    elide: Text.ElideRight
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    color: parent.highlighted ? Theme.hover : "transparent"
                }
            }
            popup: Popup {
                y: serverBox.height + 2
                width: serverBox.width
                implicitHeight: Math.min(contentItem.implicitHeight, 240) + 2
                padding: 1
                contentItem: ListView {
                    clip: true
                    implicitHeight: contentHeight
                    model: serverBox.popup.visible ? serverBox.delegateModel : null
                    currentIndex: serverBox.highlightedIndex
                }
                background: Rectangle {
                    color: Theme.surface
                    radius: Theme.radius
                    border.color: Theme.hover
                }
            }
        }
        FlatField {
            id: serverField
            visible: dlg.customSelected
            Layout.fillWidth: true
            placeholderText: "wss://example.trycloudflare.com/ws"
            onAccepted: dlg.go()
        }

        RowLayout {
            spacing: 4
            FlatButton {
                text: "Create room"
                active: !dlg.joining
                onClicked: dlg.joining = false
            }
            FlatButton {
                text: "Join room"
                active: dlg.joining
                onClicked: { dlg.joining = true; codeField.forceActiveFocus() }
            }
        }

        FlatField {
            id: codeField
            visible: dlg.joining
            Layout.fillWidth: true
            placeholderText: "Room code or couchsync:// invite link"
            onAccepted: dlg.go()
            onTextChanged: {
                const r = dlg.client.parseInvite(text)
                if (r.code) {
                    dlg.selectServer(r.server)
                    text = r.code
                }
            }
        }

        FlatField {
            id: passField
            Layout.fillWidth: true
            echoMode: TextInput.Password
            placeholderText: dlg.joining ? "Password (if the room has one)" : "Password (optional)"
            onAccepted: dlg.go()
        }

        Text {
            visible: dlg.errorText !== ""
            Layout.fillWidth: true
            text: dlg.errorText
            color: "#ff8a8a"
            wrapMode: Text.Wrap
            font.pixelSize: 12
        }

        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            FlatButton { text: "Cancel"; onClicked: dlg.close() }
            FlatButton {
                text: dlg.client.connecting ? "Connecting…" : (dlg.joining ? "Join" : "Create")
                enabled: !dlg.client.connecting
                active: true
                onClicked: dlg.go()
            }
        }
    }
}
