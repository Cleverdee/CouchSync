// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QJsonObject>
#include <QString>
#include <QTimer>

#include <functional>
#include <map>
#include <memory>
#include <optional>

// The authoritative room, hosted inside the app of whoever created it. C++ port of
// server/src/room.ts (same messages, same rules; keep the two in step). No sockets and no global
// clock: `now` is injected and outgoing messages go to each member's Send callback.
class Room
{
public:
    using Send = std::function<void(const QJsonObject &)>;
    using Now = std::function<double()>;

    static constexpr int kMaxMembers = 16;
    static constexpr int kAutoPauseAfterMs = 500;
    static constexpr int kAutoResumeDelayMs = 3000;
    static constexpr int kMembersMinIntervalMs = 500;

    // `startDelayMs`: how far ahead a play is scheduled. Longer than the slowest member's one-way
    // latency means everybody starts at the same instant.
    Room(QString code, Now now, int startDelayMs);

    // Returns the new member's id, or an empty string (after sending an `error`).
    QString join(const QString &name, Send send);
    void leave(const QString &memberId);
    // Any message after `hello`, including `ping`. Malformed ones are ignored.
    void receive(const QString &memberId, const QJsonObject &msg);

    QJsonObject snapshot() const;
    int size() const { return static_cast<int>(m_order.size()); }

private:
    struct Member {
        QString id;
        QString name;
        Send send;
        bool ready = true;
        double drift = 0;
        std::unique_ptr<QTimer> waitTimer;
    };

    Member *find(const QString &id);
    QJsonArray memberList() const;
    double expected(double t) const;
    double clampPos(double p) const;
    void commit(const QString &cause, const QString &by);
    void onStatus(Member &m, bool ready, double drift);
    void onWaitTimer(const QString &id);
    void reevaluateWaiting();
    void broadcast(const QJsonObject &msg);
    void scheduleMembers();
    void sendMembers();
    QString uniqueName(const QString &name) const;

    QString m_code;
    Now m_now;
    int m_startDelayMs;
    std::vector<std::unique_ptr<Member>> m_order;  // join order; the first one is the host
    int m_nextId = 1;
    int m_seq = 1;
    bool m_playing = false;
    double m_position = 0;
    double m_serverTime = 0;
    std::optional<QJsonObject> m_media;
    bool m_hostOnly = false;
    bool m_wait = true;
    bool m_autoPaused = false;
    QString m_cause = QStringLiteral("join");
    QString m_causeBy;
    double m_lastMembersSent = -1e18;
    QTimer m_membersTimer;
};
