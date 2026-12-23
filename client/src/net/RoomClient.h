// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "ClockSync.h"
#include "PingSchedule.h"
#include "RoomState.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <optional>

class RoomConn;

// Room client for docs/PROTOCOL.md: connect, hello/welcome, clock sync pings, intents, status, chat,
// host settings. Rooms normally run inside the host's app and go through a relay (RelayRoom.h); a
// self-hosted room server (WsConn) works too. Exposes a QML-friendly API; SyncController reads
// the Qt-free RoomState via currentState() / the stateChanged() signal.
class RoomClient : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool connecting READ connecting NOTIFY connectingChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged) // in a room (welcome received)
    Q_PROPERTY(QString roomCode READ roomCode NOTIFY roomChanged)
    Q_PROPERTY(QString memberId READ memberId NOTIFY roomChanged)
    Q_PROPERTY(bool isHost READ isHost NOTIFY membersChanged)
    Q_PROPERTY(QVariantList members READ members NOTIFY membersChanged)
    Q_PROPERTY(QVariantMap policy READ policy NOTIFY policyChanged)
    Q_PROPERTY(bool hostOnly READ hostOnly NOTIFY policyChanged)
    Q_PROPERTY(bool waitForAll READ waitForAll NOTIFY policyChanged)
    Q_PROPERTY(QVariantMap media READ media NOTIFY mediaChanged) // {title, duration} or empty
    Q_PROPERTY(QStringList waitingNames READ waitingNames NOTIFY waitingChanged)
    Q_PROPERTY(bool autoPaused READ autoPaused NOTIFY waitingChanged)
    Q_PROPERTY(bool online READ online NOTIFY onlineChanged) // false while a lost connection is being restored
    Q_PROPERTY(QString prettyCode READ prettyCode NOTIFY roomChanged)
    Q_PROPERTY(QString inviteText READ inviteText NOTIFY roomChanged) // what "Copy invite" copies
    Q_PROPERTY(double rttMs READ rttMs NOTIFY clockChanged)
    Q_PROPERTY(double offsetMs READ offsetMs NOTIFY clockChanged)
    // Remembered in QSettings.
    Q_PROPERTY(QString savedName READ savedName WRITE setSavedName NOTIFY savedChanged)
    Q_PROPERTY(QString customServer READ customServer WRITE setCustomServer NOTIFY savedChanged) // empty = no server

public:
    explicit RoomClient(QObject *parent = nullptr);
    ~RoomClient() override;

    bool connecting() const { return m_connecting; }
    bool connected() const { return m_inRoom; }
    QString roomCode() const { return m_roomCode; }
    QString memberId() const { return m_memberId; }
    bool isHost() const { return m_isHost; }
    QVariantList members() const { return m_members; }
    QVariantMap policy() const;
    bool hostOnly() const { return m_state && m_state->hostOnlyControls; }
    bool waitForAll() const { return !m_state || m_state->waitMode == couchsync::WaitMode::Wait; }
    QVariantMap media() const { return m_media; }
    QStringList waitingNames() const { return m_waitingNames; }
    bool autoPaused() const { return m_state && m_state->autoPaused; }
    bool online() const { return m_linkUp && !m_reconnecting; }
    QString prettyCode() const;
    QString inviteText() const;
    double rttMs() const { return m_clock.rtt(); }
    double offsetMs() const { return m_clock.offset(); }
    QString savedName() const;
    QString customServer() const;
    void setSavedName(const QString &name);
    void setCustomServer(const QString &server);

    // C++ side (SyncController).
    bool hasClock() const { return m_clock.hasEstimate(); }
    // The clock estimate is trustworthy enough to act on (see PingSchedule::usable); until then
    // SyncController reports `waiting` and doesn't start playback.
    bool clockReady() const { return m_pings.usable(m_clock); }
    double serverNowMs() const { return m_clock.serverNow(couchsync::steadyNowMs()); }
    const std::optional<couchsync::RoomState> &currentState() const { return m_state; }
    double mediaDuration() const { return m_media.value(QStringLiteral("duration")).toDouble(); }

    // One click: hosts a room in this app (or on the custom server, if one is set).
    Q_INVOKABLE void createRoom();
    // `invite`: anything containing a room code: the bare code, a whole pasted message, or a
    // couchsync://join/<host>/<code> link. Returns false if there is no code in it.
    Q_INVOKABLE bool joinRoom(const QString &invite);
    // The invite found in the clipboard as a pretty code, or empty. Only matches text that is
    // clearly a CouchSync invite.
    Q_INVOKABLE QString clipboardInvite() const;
    // Command line only (see main.cpp). An empty server means a relay room.
    Q_INVOKABLE void startWith(const QString &serverUrl, const QString &name, const QString &code, const QString &password);
    Q_INVOKABLE void leave();
    Q_INVOKABLE void sendChat(const QString &text);
    Q_INVOKABLE void setHostOnly(bool hostOnly);
    Q_INVOKABLE void setWaitForAll(bool wait);
    Q_INVOKABLE void copyText(const QString &text);

    void sendPlay();
    void sendPause(double position);
    void sendSeek(double position);
    void sendMediaSet(const QString &title, double duration);
    void sendStatus(bool ready, double localPos, double driftS);

signals:
    void connectingChanged();
    void connectedChanged();
    void roomChanged();
    void membersChanged();
    void policyChanged();
    void mediaChanged();
    void waitingChanged();
    void clockChanged();
    void savedChanged();
    void onlineChanged();
    void stateChanged();   // a new state was accepted (seq increased); read currentState()
    void joined(bool again); // welcome received; again = after a dropped connection
    void left();           // left or lost the room (after cleanup)
    void notAllowed();     // an intent was rejected (error not_allowed)
    void errorOccurred(const QString &code, const QString &message);
    void toast(const QString &text);
    void chatReceived(const QString &name, const QString &text, bool mine, double serverTime);

private:
    void openConn();
    void tryReconnect();
    void setLinkUp(bool up);
    void onOpened();
    void onClosed(const QString &reason);
    void onText(const QString &text);
    void send(const QJsonObject &obj);
    void handleWelcome(const QJsonObject &o);
    void handleState(const QJsonObject &o, bool fromWelcome);
    void handleMembers(const QJsonArray &arr);
    void handleError(const QJsonObject &o);
    void handlePong(const QJsonObject &o);
    void handlePongSample(const QJsonObject &o);
    void sendPing();
    void cleanup(bool emitLeft);
    QString nameOf(const QString &id) const;
    void updateWaitingNames();

    QPointer<RoomConn> m_conn;
    QString m_serverUrl; // empty = relay room
    QString m_helloName;
    QString m_helloRoom; // empty = create
    QString m_helloPassword;
    bool m_connecting = false;
    bool m_inRoom = false;
    bool m_linkUp = true;
    bool m_reconnecting = false;
    double m_reconnectUntil = 0;
    QTimer m_reconnectTimer;
    bool m_fatalHandled = false;
    QString m_roomCode;
    QString m_memberId;
    bool m_isHost = false;
    QVariantList m_members;
    QVariantMap m_media;
    QStringList m_waitingIds;
    QStringList m_waitingNames;
    std::optional<couchsync::RoomState> m_state;
    couchsync::ClockSync m_clock;
    QTimer m_pingTimer;
    couchsync::PingSchedule m_pings;
    couchsync::SendRate m_sendRate;
    bool m_pingHeld = false;  // a ping is being held back (see PingSchedule::mayPing)
    int m_pingCount = 0;
};
