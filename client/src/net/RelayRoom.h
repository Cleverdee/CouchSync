// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "RelayCrypto.h"
#include "RoomConn.h"

#include <QHash>
#include <QJsonObject>
#include <QPointer>
#include <QSet>
#include <QTimer>

#include <memory>
#include <optional>

class MqttConn;
class Room;

// Relay rooms: no room server at all. The app that creates the room runs it (Room) and everybody
// talks to it through a free public MQTT broker, end-to-end encrypted (RelayCrypto).
// See docs/PROTOCOL.md, "Relay rooms".

// Encrypted, self-reconnecting pipe to one relay topic.
class RelayLink : public QObject
{
    Q_OBJECT
public:
    RelayLink(const QString &code, const QString &inboxSuffix, QObject *parent);
    ~RelayLink() override;

    void start(MqttConn *existing = nullptr);  // `existing`: an already opened connection to reuse
    void send(const QString &suffix, const QJsonObject &envelope);
    bool isUp() const { return m_up; }

signals:
    void up();    // subscribed; also after every reconnect
    void down();
    void received(const QJsonObject &envelope);

private:
    void attach(MqttConn *conn);
    void retry();

    RelayCrypto m_crypto;
    int m_slot;
    QString m_inbox;
    QPointer<MqttConn> m_mqtt;
    QTimer m_retryTimer;
    int m_retryMs = 500;
    bool m_up = false;
};

// The host's side: finds a relay, makes the invite code, runs the Room and serves the guests.
// For its own RoomClient it looks like any other connection.
class RelayHostConn : public RoomConn
{
    Q_OBJECT
public:
    explicit RelayHostConn(QObject *parent = nullptr);
    ~RelayHostConn() override;

    void open();
    void sendText(const QString &text) override;
    bool isOpen() const override { return m_room != nullptr; }
    void shutdown() override;

signals:
    void linkChanged(bool up);

private:
    struct Guest {
        QString session;
        QString memberId;
        double lastIn = -1;
        double lastOut = 0;
        double lastSeenMs = 0;
    };

    void tryNextRelay();
    void useRelay(int slot, MqttConn *conn);
    void onEnvelope(const QJsonObject &e);
    void sendToGuest(const QString &guestId, const QString &session, const QJsonObject &msg);
    void dropGuest(const QString &guestId);
    void sweep();

    QHash<int, QPointer<MqttConn>> m_candidates;
    QTimer m_nextCandidate;
    int m_tried = 0;
    int m_failed = 0;

    std::unique_ptr<Room> m_room;
    RelayLink *m_link = nullptr;
    QString m_selfId;  // the host's own member id
    QHash<QString, Guest> m_guests;
    QSet<QString> m_seenSessions;  // a replayed hello must not open a second session
    QTimer m_sweep;
};

// A guest's side.
class RelayConn : public RoomConn
{
    Q_OBJECT
public:
    explicit RelayConn(QObject *parent = nullptr);

    void open(const QString &code);
    void sendText(const QString &text) override;
    bool isOpen() const override { return m_link && m_opened && !m_closed; }
    void shutdown() override;

    static bool isKnownRelay(const QString &code);

signals:
    void linkChanged(bool up);

private:
    void sendMessage(const QJsonObject &msg);
    void onEnvelope(const QJsonObject &e);
    void onWatchdog();
    void fail(const QString &reason);

    RelayLink *m_link = nullptr;
    QString m_session;
    double m_lastIn = -1;
    double m_lastOut = 0;
    double m_startedMs = 0;
    double m_lastHeardMs = 0;
    bool m_opened = false;
    bool m_heard = false;
    bool m_closed = false;
    QTimer m_watchdog;
};
