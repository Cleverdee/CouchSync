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
#include <utility>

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
constexpr double kGuestSilenceMs = 45'000;  // members report every second
constexpr double kHostSilenceMs = 30'000;
constexpr double kNoAnswerMs = 12'000;
constexpr double kHelloAgainMs = 2'500;
constexpr int kFirstRetryMs = 500;
constexpr int kMaxRetryMs = 5'000;
constexpr int kSweepMs = 2'000;
constexpr int kRefreshSweeps = 3;  // repeat the room state this often, in case a change got lost

void openRelay(MqttConn *conn, std::size_t i)
{
    // Dev/test hook: go through local TCP proxies, to try out bad connections. Relay i is at port + i.
    static const int proxy = qEnvironmentVariableIntValue("COUCHSYNC_RELAY_PROXY");
    conn->open(QString::fromLatin1(kRelays[i].host), kRelays[i].port, proxy > 0 ? static_cast<quint16>(proxy + i) : 0);
}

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
      m_inbox(m_crypto.topic() + QLatin1Char('/') + inboxSuffix), m_legs(kRelays.size())
{
    for (std::size_t i = 0; i < m_legs.size(); ++i) {
        QTimer *retry = m_legs[i].retry = new QTimer(this);
        retry->setSingleShot(true);
        connect(retry, &QTimer::timeout, this, [this, i] { connectLeg(i); });
    }
}

RelayLink::~RelayLink()
{
    for (const Leg &leg : m_legs)
        if (leg.conn)
            leg.conn->shutdown();
}

void RelayLink::start(MqttConn *existing)
{
    for (std::size_t i = 0; i < m_legs.size(); ++i) {
        if (existing && static_cast<int>(i) == m_slot) {
            attach(i, existing);
            existing->subscribe(m_inbox);
        } else {
            connectLeg(i);
        }
    }
}

void RelayLink::connectLeg(std::size_t i)
{
    auto *conn = new MqttConn;
    attach(i, conn);
    connect(conn, &MqttConn::opened, this, [this, conn] { conn->subscribe(m_inbox); });
    openRelay(conn, i);
}

void RelayLink::attach(std::size_t i, MqttConn *conn)
{
    m_legs[i].conn = conn;
    connect(conn, &MqttConn::subscribed, this, [this, i] {
        syncLog(QStringLiteral("relay %1 connected").arg(QLatin1String(kRelays[i].host)));
        m_legs[i].up = true;
        m_legs[i].retryMs = kFirstRetryMs;
        emit up();
    });
    connect(conn, &MqttConn::closed, this, [this, i, conn](const QString &reason) {
        Leg &leg = m_legs[i];
        syncLog(QStringLiteral("relay %1 lost: %2").arg(QLatin1String(kRelays[i].host), reason));
        conn->shutdown();
        leg.conn = nullptr;
        const bool wasUp = std::exchange(leg.up, false);
        leg.retry->start(leg.retryMs);
        leg.retryMs = std::min(leg.retryMs * 2, kMaxRetryMs);
        if (wasUp && !isUp())
            emit down();
    });
    connect(conn, &MqttConn::message, this, [this](const QString &topic, const QByteArray &payload) {
        if (topic != m_inbox)
            return;
        if (const auto plain = m_crypto.open(topic, payload))
            emit received(QJsonDocument::fromJson(*plain).object());
    });
}

bool RelayLink::isUp() const
{
    return std::any_of(m_legs.cbegin(), m_legs.cend(), [](const Leg &leg) { return leg.up; });
}

void RelayLink::send(const QString &suffix, const QJsonObject &envelope)
{
    const QString topic = m_crypto.topic() + QLatin1Char('/') + suffix;
    const QByteArray sealed = m_crypto.seal(topic, QJsonDocument(envelope).toJson(QJsonDocument::Compact));
    publish(topic, sealed);

    // What people do and say must arrive, so send it again (the same message: the other side takes it
    // once). Everything else is repeated regularly anyway.
    const QString type = envelope.value("m").toObject().value("type").toString();
    if (type == QLatin1String("chat"))
        for (const int ms : {2000, 5000, 10'000})
            QTimer::singleShot(ms, this, [this, topic, sealed] { publish(topic, sealed); });
    else if (type.startsWith(QLatin1String("intent.")) || type == QLatin1String("media.set"))
        for (const int ms : {800, 2500})
            QTimer::singleShot(ms, this, [this, topic, sealed] { publish(topic, sealed); });
}

void RelayLink::publish(const QString &topic, const QByteArray &sealed)
{
    for (const Leg &leg : m_legs)
        if (leg.up && leg.conn)
            leg.conn->publish(topic, sealed);
}

// ---- RelayHostConn -------------------------------------------------------------------

RelayHostConn::RelayHostConn(QObject *parent) : RoomConn(parent)
{
    m_nextCandidate.setInterval(kRelayStaggerMs);
    connect(&m_nextCandidate, &QTimer::timeout, this, &RelayHostConn::tryNextRelay);
    m_sweep.setInterval(kSweepMs);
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
    openRelay(conn, static_cast<std::size_t>(slot));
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
        if (!m_sweep.isActive()) {
            m_sweep.start();
            emit opened();
            return;
        }
        // A relay is back: guests who only had that one missed whatever we sent meanwhile.
        for (Guest &g : m_guests)
            g.lastSeenMs = steadyNowMs();
        refreshGuests();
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

void RelayHostConn::refreshGuests()
{
    for (auto it = m_guests.cbegin(); it != m_guests.cend(); ++it)
        sendToGuest(it.key(), it->session, m_room->snapshot());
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
        if (m_seenSessions.contains(session)) {
            // Asked again: our answer got lost.
            const auto known = m_guests.find(id);
            if (known != m_guests.end() && known->session == session && known->window.accept(n, type)) {
                sendToGuest(id, session, known->welcome);
                sendToGuest(id, session, m_room->snapshot());
            }
            return;
        }
        m_seenSessions.insert(session);
        dropGuest(id);  // the same app coming back
        Guest guest;
        guest.session = session;
        guest.lastSeenMs = steadyNowMs();
        guest.window.accept(n, type);
        m_guests.insert(id, guest);
        const auto reply = [this, id, session](const QJsonObject &o) {
            const auto g = m_guests.find(id);
            if (g != m_guests.end() && g->session == session && o.value("type").toString() == QLatin1String("welcome"))
                g->welcome = o;
            sendToGuest(id, session, o);
        };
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
    if (it == m_guests.end() || it->session != session || !it->window.accept(n, type))
        return;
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
    if (++m_sweeps % kRefreshSweeps == 0)
        refreshGuests();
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
        if (!m_heard)
            return; // the watchdog repeats the hello
        sendMessage({{"type", "resync"}});  // we may have missed something
        emit linkChanged(true);
    });
    m_link->start();
    m_watchdog.start();
}

void RelayConn::sendText(const QString &text)
{
    const QJsonObject msg = parse(text);
    if (msg.value("type").toString() == QLatin1String("hello")) {
        m_hello = msg;
        m_helloMs = steadyNowMs();
    }
    sendMessage(msg);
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
    const QJsonObject msg = e.value("m").toObject();
    const QString type = msg.value("type").toString();
    if (m_closed || e.value("s").toString() != m_session || !m_window.accept(n, type))
        return;
    m_lastHeardMs = steadyNowMs();
    if (type == QLatin1String("welcome") && std::exchange(m_heard, true))
        return; // the answer to a repeated hello
    if (!m_heard && type != QLatin1String("error"))
        return; // overtook the welcome, which has it all
    m_heard = true;
    emit textReceived(dump(msg));
}

void RelayConn::onWatchdog()
{
    const double now = steadyNowMs();
    if (m_heard) {
        if (now - m_lastHeardMs > kHostSilenceMs)
            fail(QStringLiteral("lost contact with the host"));
    } else if (m_opened && !m_hello.isEmpty() && now - m_helloMs > kHelloAgainMs
               && now - m_startedMs < kNoAnswerMs) {
        m_helloMs = now;
        sendMessage(m_hello);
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
