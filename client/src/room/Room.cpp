// SPDX-License-Identifier: GPL-3.0-or-later
#include "Room.h"

#include <QJsonArray>

#include <algorithm>
#include <cmath>

namespace {

bool finite(const QJsonValue &v)
{
    return v.isDouble() && std::isfinite(v.toDouble());
}

QJsonObject error(const char *code, const char *message)
{
    return {{"type", "error"}, {"code", code}, {"message", message}};
}

}  // namespace

Room::Room(QString code, Now now, int startDelayMs)
    : m_code(std::move(code)), m_now(std::move(now)), m_startDelayMs(startDelayMs), m_serverTime(m_now())
{
    m_membersTimer.setSingleShot(true);
    QObject::connect(&m_membersTimer, &QTimer::timeout, &m_membersTimer, [this] { sendMembers(); });
}

Room::Member *Room::find(const QString &id)
{
    for (const auto &m : m_order)
        if (m->id == id)
            return m.get();
    return nullptr;
}

QString Room::uniqueName(const QString &name) const
{
    const auto taken = [this](const QString &n) {
        return std::any_of(m_order.begin(), m_order.end(),
                           [&](const auto &m) { return m->name.compare(n, Qt::CaseInsensitive) == 0; });
    };
    if (!taken(name))
        return name;
    for (int n = 2;; ++n) {
        const QString candidate = QStringLiteral("%1 (%2)").arg(name).arg(n);
        if (!taken(candidate))
            return candidate;
    }
}

QString Room::join(const QString &rawName, Send send)
{
    const QString name = rawName.trimmed().left(32);
    if (name.isEmpty()) {
        send(error("bad_message", "a name is required"));
        return {};
    }
    if (size() >= kMaxMembers) {
        send(error("room_full", "This room is full"));
        return {};
    }
    auto m = std::make_unique<Member>();
    m->id = QStringLiteral("m%1").arg(m_nextId++);
    m->name = uniqueName(name);
    m->send = std::move(send);
    const QString id = m->id;
    if (m_order.empty())
        m_causeBy = id;
    m_order.push_back(std::move(m));

    m_order.back()->send({{"type", "welcome"},
                          {"memberId", id},
                          {"room", m_code},
                          {"serverTime", m_now()},
                          {"state", snapshot()},
                          {"members", memberList()}});
    scheduleMembers();
    return id;
}

void Room::leave(const QString &memberId)
{
    const auto it = std::find_if(m_order.begin(), m_order.end(), [&](const auto &m) { return m->id == memberId; });
    if (it == m_order.end())
        return;
    m_order.erase(it);
    if (m_order.empty())
        return;
    reevaluateWaiting();
    scheduleMembers();
}

void Room::receive(const QString &memberId, const QJsonObject &msg)
{
    const double now = m_now();
    Member *m = find(memberId);
    if (!m)
        return;
    const QString type = msg.value("type").toString();
    const bool isHost = m == m_order.front().get();

    if (type == QLatin1String("ping")) {
        if (finite(msg.value("t0")))
            m->send({{"type", "pong"}, {"t0", msg.value("t0")}, {"t1", now}, {"t2", m_now()}});
        return;
    }
    if (type == QLatin1String("resync")) {  // relay rooms: a guest whose link dropped for a moment
        m->send(snapshot());
        return;
    }
    if (type == QLatin1String("status")) {
        const QString state = msg.value("state").toString();
        if ((state == QLatin1String("ready") || state == QLatin1String("waiting")) && finite(msg.value("drift")))
            onStatus(*m, state == QLatin1String("ready"), msg.value("drift").toDouble());
        return;
    }
    if (type == QLatin1String("chat")) {
        const QString text = msg.value("text").toString().left(500);
        if (!text.isEmpty())
            broadcast({{"type", "chat"}, {"from", m->id}, {"name", m->name}, {"text", text}, {"serverTime", now}});
        return;
    }

    const bool hostOnlyMessage = type == QLatin1String("media.set") || type == QLatin1String("intent.setPolicy");
    const bool intent = type == QLatin1String("intent.play") || type == QLatin1String("intent.pause")
                        || type == QLatin1String("intent.seek");
    if (!hostOnlyMessage && !intent)
        return;
    if (!isHost && (hostOnlyMessage || m_hostOnly)) {
        m->send(error("not_allowed", "Only the host can do that"));
        return;
    }

    if (type == QLatin1String("media.set")) {
        const QString title = msg.value("title").toString().left(512);
        if (title.isEmpty() || !finite(msg.value("duration")) || msg.value("duration").toDouble() < 0)
            return;
        m_media = QJsonObject{{"title", title}, {"duration", msg.value("duration")}};
        m_playing = false;
        m_position = 0;
        m_serverTime = now;
        m_autoPaused = false;
        commit(QStringLiteral("media"), m->id);
    } else if (type == QLatin1String("intent.setPolicy")) {
        const QString controls = msg.value("controls").toString();
        const QString wait = msg.value("waitMode").toString();
        if (!controls.isEmpty())
            m_hostOnly = controls == QLatin1String("host");
        if (!wait.isEmpty())
            m_wait = wait == QLatin1String("wait");
        if (!m_wait)
            m_autoPaused = false;
        commit(QStringLiteral("policy"), m->id);
    } else if (type == QLatin1String("intent.play")) {
        m_position = expected(now);
        m_playing = true;
        m_serverTime = now + m_startDelayMs;
        m_autoPaused = false;
        commit(QStringLiteral("play"), m->id);
    } else if (finite(msg.value("position"))) {
        m_position = clampPos(msg.value("position").toDouble());
        if (type == QLatin1String("intent.pause")) {
            m_playing = false;
            m_serverTime = now;
            m_autoPaused = false;
            commit(QStringLiteral("pause"), m->id);
        } else {
            m_serverTime = m_playing ? now + m_startDelayMs : now;
            commit(QStringLiteral("seek"), m->id);
        }
    }
}

// ---- state ------------------------------------------------------------------------

QJsonObject Room::snapshot() const
{
    QJsonArray waiting;
    for (const auto &m : m_order)
        if (!m->ready)
            waiting.append(m->id);
    return {{"type", "state"},
            {"seq", m_seq},
            {"playing", m_playing},
            {"position", m_position},
            {"serverTime", m_serverTime},
            {"rate", 1.0},
            {"media", m_media ? QJsonValue(*m_media) : QJsonValue(QJsonValue::Null)},
            {"policy", QJsonObject{{"controls", m_hostOnly ? "host" : "all"}, {"waitMode", m_wait ? "wait" : "nowait"}}},
            {"waitingFor", waiting},
            {"autoPaused", m_autoPaused},
            {"cause", QJsonObject{{"type", m_cause}, {"by", m_causeBy.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(m_causeBy)}}}};
}

QJsonArray Room::memberList() const
{
    QJsonArray list;
    for (const auto &m : m_order)
        list.append(QJsonObject{{"id", m->id},
                                {"name", m->name},
                                {"host", m == m_order.front()},
                                {"state", m->ready ? "ready" : "waiting"},
                                {"drift", m->drift}});
    return list;
}

double Room::expected(double t) const
{
    return m_playing && t > m_serverTime ? m_position + (t - m_serverTime) / 1000.0 : m_position;
}

double Room::clampPos(double p) const
{
    const double hi = m_media ? m_media->value("duration").toDouble() : 1e12;
    return std::clamp(p, 0.0, hi);
}

void Room::commit(const QString &cause, const QString &by)
{
    ++m_seq;
    m_cause = cause;
    m_causeBy = by;
    broadcast(snapshot());
}

// ---- wait-for-everyone --------------------------------------------------------------

void Room::onStatus(Member &m, bool ready, double drift)
{
    const bool stateChanged = m.ready != ready;
    const bool driftChanged = m.drift != drift;
    m.ready = ready;
    m.drift = drift;
    if (stateChanged) {
        m.waitTimer.reset();
        // Only a wait that begins while playing can trigger an autopause.
        if (!ready && m_playing) {
            m.waitTimer = std::make_unique<QTimer>();
            m.waitTimer->setSingleShot(true);
            QObject::connect(m.waitTimer.get(), &QTimer::timeout, m.waitTimer.get(),
                             [this, id = m.id] { onWaitTimer(id); });
            m.waitTimer->start(kAutoPauseAfterMs);
        }
        reevaluateWaiting();
    }
    if (stateChanged || driftChanged)
        scheduleMembers();
}

void Room::onWaitTimer(const QString &id)
{
    const Member *m = find(id);
    if (!m || m->ready || !m_playing || !m_wait)
        return;
    const double now = m_now();
    m_position = expected(now);
    m_playing = false;
    m_serverTime = now;
    m_autoPaused = true;
    commit(QStringLiteral("autopause"), {});
}

void Room::reevaluateWaiting()
{
    const bool everyoneReady = std::all_of(m_order.begin(), m_order.end(), [](const auto &m) { return m->ready; });
    if (m_autoPaused && m_wait && everyoneReady) {
        m_playing = true;
        m_serverTime = m_now() + kAutoResumeDelayMs;
        m_autoPaused = false;
        commit(QStringLiteral("autoresume"), {});
    } else if (m_playing || m_autoPaused) {
        commit(m_cause, m_causeBy);  // waitingFor changed; publish it with the existing cause
    }
}

// ---- output ---------------------------------------------------------------------------

void Room::broadcast(const QJsonObject &msg)
{
    // Copy the callbacks: a send may drop a member (its connection failing) while we iterate.
    std::vector<Send> targets;
    for (const auto &m : m_order)
        targets.push_back(m->send);
    for (const Send &send : targets)
        send(msg);
}

void Room::scheduleMembers()
{
    if (m_membersTimer.isActive())
        return;
    const double wait = m_lastMembersSent + kMembersMinIntervalMs - m_now();
    if (wait <= 0)
        sendMembers();
    else
        m_membersTimer.start(static_cast<int>(std::ceil(wait)));
}

void Room::sendMembers()
{
    m_lastMembersSent = m_now();
    broadcast({{"type", "members"}, {"members", memberList()}});
}
