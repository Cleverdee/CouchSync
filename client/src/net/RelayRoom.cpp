// SPDX-License-Identifier: GPL-3.0-or-later
#include "RelayRoom.h"

#include "ClockSync.h"
#include "MqttConn.h"
#include "SyncLog.h"
#include "../room/Room.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QRegularExpression>

#include <algorithm>
#include <array>

using couchsync::steadyNowMs;
using couchsync::syncLog;

namespace {

struct Relay {
    const char *host;
    quint16 port;
};

// Free public MQTT brokers, TLS with ordinary certificates. The first character of an invite code
// stores the index: only ever append (up to RelayCrypto::kRelaySlots), never reorder.
constexpr std::array kRelays{
    Relay{"broker.hivemq.com", 8883},
    Relay{"broker.emqx.io", 8883},
    Relay{"test.mosquitto.org", 8886},
};

const QString kToHost = QStringLiteral("h");
constexpr int kRelayStaggerMs = 400;      // head start of each relay over the next one
constexpr int kStartDelayMs = 350;        // Room start delay: covers one trip through a relay
constexpr double kGuestSilenceMs = 20'000;  // members report every second
constexpr double kHostSilenceMs = 20'000;
constexpr double kNoAnswerMs = 8'000;
constexpr int kMaxRetryMs = 5'000;

// Identifies this app run, so a reconnecting guest replaces its old self instead of joining twice.
const QString &guestId()
{
    static const QString id = RelayCrypto::randomId();
    return id;
}

QString guestSuffix(const QString &id)
{
    return QStringLiteral("c/") + id;
}

QJsonObject parse(const QString &text)
{
    return QJsonDocument::fromJson(text.toUtf8()).object();
}

QString dump(const QJsonObject &o)
{
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

}  // namespace

// ---- RelayLink ----------------------------------------------------------------------

RelayLink::RelayLink(const QString &code, const QString &inboxSuffix, QObject *parent)
    : QObject(parent), m_crypto(code), m_slot(RelayCrypto::relaySlot(code)),
      m_inbox(m_crypto.topic() + QLatin1Char('/') + inboxSuffix)
{
    m_retryTimer.setSingleShot(true);
    connect(&m_retryTimer, &QTimer::timeout, this, [this] { start(); });
}

RelayLink::~RelayLink()
{
    if (m_mqtt)
        m_mqtt->shutdown();
}

void RelayLink::start(MqttConn *existing)
{
    if (existing) {
        attach(existing);
        existing->subscribe(m_inbox);
        return;
    }
    auto *conn = new MqttConn;
    attach(conn);
    connect(conn, &MqttConn::opened, this, [this, conn] { conn->subscribe(m_inbox); });
    const Relay &r = kRelays[static_cast<std::size_t>(m_slot)];
    conn->open(QString::fromLatin1(r.host), r.port);
}

void RelayLink::attach(MqttConn *conn)
{
    m_mqtt = conn;
    connect(conn, &MqttConn::subscribed, this, [this] {
        m_up = true;
        m_retryMs = 500;
        emit up();
    });
    connect(conn, &MqttConn::closed, this, [this, conn](const QString &reason) {
        syncLog(QStringLiteral("relay link lost: %1").arg(reason));
        conn->shutdown();
        m_mqtt = nullptr;
        retry();
    });
    connect(conn, &MqttConn::message, this, [this](const QString &topic, const QByteArray &payload) {
        if (topic != m_inbox)
            return;
        if (const auto plain = m_crypto.open(topic, payload))
            emit received(QJsonDocument::fromJson(*plain).object());
    });
}

void RelayLink::retry()
{
    const bool wasUp = m_up;
    m_up = false;
    m_retryTimer.start(m_retryMs);
    m_retryMs = std::min(m_retryMs * 2, kMaxRetryMs);
    if (wasUp)
        emit down();
}

void RelayLink::send(const QString &suffix, const QJsonObject &envelope)
{
    if (!m_up || !m_mqtt)
        return;
    const QString topic = m_crypto.topic() + QLatin1Char('/') + suffix;
    m_mqtt->publish(topic, m_crypto.seal(topic, QJsonDocument(envelope).toJson(QJsonDocument::Compact)));
}

// ---- RelayHostConn -------------------------------------------------------------------

RelayHostConn::RelayHostConn(QObject *parent) : RoomConn(parent)
{
    m_nextCandidate.setInterval(kRelayStaggerMs);
    connect(&m_nextCandidate, &QTimer::timeout, this, &RelayHostConn::tryNextRelay);
    m_sweep.setInterval(2000);
    connect(&m_sweep, &QTimer::timeout, this, &RelayHostConn::sweep);
}

RelayHostConn::~RelayHostConn()
{
    for (const auto &c : std::as_const(m_candidates))
        if (c)
            c->shutdown();
}

void RelayHostConn::open()
{
    tryNextRelay();
    m_nextCandidate.start();
}

// Races the relays: the first one to answer is reachable and usually also the closest.
void RelayHostConn::tryNextRelay()
{
    if (m_tried >= static_cast<int>(kRelays.size())) {
        m_nextCandidate.stop();
        return;
    }
    const int slot = m_tried++;
    auto *conn = new MqttConn;
    m_candidates.insert(slot, conn);
    connect(conn, &MqttConn::opened, this, [this, slot, conn] { useRelay(slot, conn); });
    connect(conn, &MqttConn::closed, this, [this, slot, conn](const QString &reason) {
        syncLog(QStringLiteral("relay %1 unavailable: %2").arg(QLatin1String(kRelays[static_cast<std::size_t>(slot)].host), reason));
        m_candidates.remove(slot);
        conn->shutdown();
        if (++m_failed == static_cast<int>(kRelays.size()))
            emit closed(QStringLiteral("no relay could be reached. Are you online?"));
    });
    const Relay &r = kRelays[static_cast<std::size_t>(slot)];
    conn->open(QString::fromLatin1(r.host), r.port);
}

void RelayHostConn::useRelay(int slot, MqttConn *conn)
{
    m_nextCandidate.stop();
    m_candidates.remove(slot);
    conn->disconnect(this);
    for (const auto &c : std::as_const(m_candidates)) {
        if (c) {
            c->disconnect(this);
            c->shutdown();
        }
    }
    m_candidates.clear();
    syncLog(QStringLiteral("hosting through relay %1").arg(QLatin1String(kRelays[static_cast<std::size_t>(slot)].host)));

    const QString code = RelayCrypto::makeCode(slot);
    const double epoch = static_cast<double>(QDateTime::currentMSecsSinceEpoch()) - steadyNowMs();
    m_room = std::make_unique<Room>(code, [epoch] { return epoch + steadyNowMs(); }, kStartDelayMs);

    m_link = new RelayLink(code, kToHost, this);
    connect(m_link, &RelayLink::received, this, &RelayHostConn::onEnvelope);
    connect(m_link, &RelayLink::down, this, [this] { emit linkChanged(false); });
    connect(m_link, &RelayLink::up, this, [this] {
        if (m_selfId.isEmpty()) {
            m_sweep.start();
            emit opened();
            return;
        }
        // Back after an outage: whatever we sent meanwhile is lost, so bring everyone up to date.
        for (auto it = m_guests.begin(); it != m_guests.end(); ++it) {
            it->lastSeenMs = steadyNowMs();
            sendToGuest(it.key(), it->session, m_room->snapshot());
        }
        emit linkChanged(true);
    });
    m_link->start(conn);
}

// The host's own RoomClient. Both directions are queued, like a real socket, so neither side ever
// re-enters the other.
void RelayHostConn::sendText(const QString &text)
{
    QMetaObject::invokeMethod(this, [this, msg = parse(text)] {
        if (!m_room)
            return;
        if (msg.value("type").toString() == QLatin1String("hello")) {
            if (m_selfId.isEmpty())
                m_selfId = m_room->join(msg.value("name").toString(), [this](const QJsonObject &o) {
                    QMetaObject::invokeMethod(this, [this, t = dump(o)] { emit textReceived(t); }, Qt::QueuedConnection);
                });
            return;
        }
        m_room->receive(m_selfId, msg);
    }, Qt::QueuedConnection);
}

void RelayHostConn::sendToGuest(const QString &id, const QString &session, const QJsonObject &msg)
{
    const auto it = m_guests.find(id);
    if (it == m_guests.end() || it->session != session || !m_link)
        return;
    it->lastOut += 1;
    m_link->send(guestSuffix(id), {{"s", session}, {"n", it->lastOut}, {"m", msg}});
}

void RelayHostConn::onEnvelope(const QJsonObject &e)
{
    const QString id = e.value("c").toString();
    const QString session = e.value("s").toString();
    const double n = e.value("n").toDouble();
    const QJsonObject msg = e.value("m").toObject();
    const QString type = msg.value("type").toString();
    static const QRegularExpression idPattern(QStringLiteral("^[0-9a-f]{16}$"));
    if (!m_room || m_selfId.isEmpty() || !idPattern.match(id).hasMatch() || session.isEmpty())
        return;

    if (type == QLatin1String("hello")) {
        if (m_seenSessions.contains(session))
            return;
        m_seenSessions.insert(session);
        dropGuest(id);  // the same app coming back
        m_guests.insert(id, Guest{session, {}, n, 0, steadyNowMs()});
        const auto reply = [this, id, session](const QJsonObject &o) { sendToGuest(id, session, o); };
        if (msg.value("protocol").toInt() != 1) {
            reply({{"type", "error"}, {"code", "protocol_mismatch"},
                   {"message", "You and the host have different CouchSync versions. Update both and try again."}});
            m_guests.remove(id);
            return;
        }
        const QString memberId = m_room->join(msg.value("name").toString(), reply);
        if (memberId.isEmpty())
            m_guests.remove(id);
        else
            m_guests[id].memberId = memberId;
        return;
    }

    const auto it = m_guests.find(id);
    if (it == m_guests.end() || it->session != session || n <= it->lastIn)
        return;
    it->lastIn = n;
    it->lastSeenMs = steadyNowMs();
    if (type == QLatin1String("bye"))
        dropGuest(id);
    else
        m_room->receive(it->memberId, msg);
}

void RelayHostConn::dropGuest(const QString &id)
{
    const QString memberId = m_guests.take(id).memberId;
    if (!memberId.isEmpty())
        m_room->leave(memberId);
}

void RelayHostConn::sweep()
{
    if (!m_link->isUp())
        return;
    const double now = steadyNowMs();
    QStringList gone;
    for (auto it = m_guests.cbegin(); it != m_guests.cend(); ++it)
        if (now - it->lastSeenMs > kGuestSilenceMs)
            gone << it.key();
    for (const QString &id : std::as_const(gone))
        dropGuest(id);
}

void RelayHostConn::shutdown()
{
    disconnect();
    m_nextCandidate.stop();
    m_sweep.stop();
    const QStringList ids = m_guests.keys();
    for (const QString &id : ids)
        sendToGuest(id, m_guests[id].session,
                    {{"type", "error"}, {"code", "room_closed"}, {"message", "The host closed the room"}});
    m_guests.clear();
    delete m_link;  // flushes
    m_link = nullptr;
    m_room.reset();
    deleteLater();
}

// ---- RelayConn -----------------------------------------------------------------------

RelayConn::RelayConn(QObject *parent) : RoomConn(parent)
{
    m_watchdog.setInterval(1000);
    connect(&m_watchdog, &QTimer::timeout, this, &RelayConn::onWatchdog);
}

bool RelayConn::isKnownRelay(const QString &code)
{
    const int slot = RelayCrypto::relaySlot(code);
    return slot >= 0 && slot < static_cast<int>(kRelays.size());
}

void RelayConn::open(const QString &code)
{
    m_session = RelayCrypto::randomId();
    m_startedMs = steadyNowMs();
    m_link = new RelayLink(code, guestSuffix(guestId()), this);
    connect(m_link, &RelayLink::received, this, &RelayConn::onEnvelope);
    connect(m_link, &RelayLink::down, this, [this] { emit linkChanged(false); });
    connect(m_link, &RelayLink::up, this, [this] {
        if (!m_opened) {
            m_opened = true;
            m_startedMs = steadyNowMs();
            emit opened();
            return;
        }
        sendMessage({{"type", "resync"}});  // we may have missed something
        emit linkChanged(true);
    });
    m_link->start();
    m_watchdog.start();
}

void RelayConn::sendText(const QString &text)
{
    sendMessage(parse(text));
}

void RelayConn::sendMessage(const QJsonObject &msg)
{
    m_lastOut += 1;
    if (m_link)
        m_link->send(kToHost, {{"c", guestId()}, {"s", m_session}, {"n", m_lastOut}, {"m", msg}});
}

void RelayConn::onEnvelope(const QJsonObject &e)
{
    const double n = e.value("n").toDouble();
    if (m_closed || e.value("s").toString() != m_session || n <= m_lastIn)
        return;
    m_lastIn = n;
    m_heard = true;
    m_lastHeardMs = steadyNowMs();
    emit textReceived(dump(e.value("m").toObject()));
}

void RelayConn::onWatchdog()
{
    const double now = steadyNowMs();
    if (m_heard) {
        if (now - m_lastHeardMs > kHostSilenceMs)
            fail(QStringLiteral("lost contact with the host"));
    } else if (now - m_startedMs > (m_opened ? kNoAnswerMs : 2 * kNoAnswerMs)) {
        fail(m_opened ? QStringLiteral("nobody is hosting that room. Check the code, or ask your friend to open it again")
                      : QStringLiteral("the relay can't be reached. Are you online?"));
    }
}

void RelayConn::fail(const QString &reason)
{
    if (m_closed)
        return;
    m_closed = true;
    m_watchdog.stop();
    emit closed(reason);
}

void RelayConn::shutdown()
{
    disconnect();
    m_watchdog.stop();
    if (m_opened)
        sendMessage({{"type", "bye"}});
    delete m_link;  // flushes
    m_link = nullptr;
    deleteLater();
}
