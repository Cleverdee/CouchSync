// SPDX-License-Identifier: GPL-3.0-or-later
#include "RoomClient.h"

#include "RelayRoom.h"
#include "SyncLog.h"
#include "WsConn.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSettings>
#include <QUrl>

#include <algorithm>
#include <cmath>

using couchsync::syncLog;

namespace {

constexpr int kProtocol = 1;
constexpr double kReconnectForMs = 600'000;
constexpr int kReconnectEveryMs = 1'500;

QString fmtTime(double sec)
{
    const int s = static_cast<int>(std::max(0.0, std::floor(sec + 0.01)));
    const int h = s / 3600;
    const int m = (s % 3600) / 60;
    const int ss = s % 60;
    if (h > 0)
        return QStringLiteral("%1:%2:%3").arg(h).arg(m, 2, 10, QLatin1Char('0')).arg(ss, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1:%2").arg(m).arg(ss, 2, 10, QLatin1Char('0'));
}

// Accepts "example.com", "https://example.com" or a full ws(s):// URL.
QString serverUrlFrom(const QString &text)
{
    const QString t = text.trimmed();
    if (t.isEmpty() || t.startsWith(QLatin1String("ws://")) || t.startsWith(QLatin1String("wss://")))
        return t;
    const QString host = t.section(QStringLiteral("://"), -1).section(QLatin1Char('/'), 0, 0);
    const bool plain = t.startsWith(QLatin1String("http://")) || host.startsWith(QLatin1String("localhost"));
    return QStringLiteral("%1://%2/ws").arg(plain ? QStringLiteral("ws") : QStringLiteral("wss"), host);
}

// "host[:port]" from a ws:// URL string, for invite links.
QString hostPortOf(const QString &serverUrl)
{
    const QUrl u(serverUrl);
    if (u.host().isEmpty())
        return {};
    QString hp = u.host();
    if (u.port() > 0)
        hp += QStringLiteral(":%1").arg(u.port());
    return hp;
}

}  // namespace

RoomClient::RoomClient(QObject *parent) : QObject(parent)
{
    m_pingTimer.setSingleShot(true);
    connect(&m_pingTimer, &QTimer::timeout, this, &RoomClient::sendPing);
    m_reconnectTimer.setSingleShot(true);
    connect(&m_reconnectTimer, &QTimer::timeout, this, &RoomClient::tryReconnect);
}

RoomClient::~RoomClient()
{
    if (m_conn)
        m_conn->shutdown();
}

QString RoomClient::savedName() const
{
    const QString saved = QSettings().value(QStringLiteral("room/name")).toString().trimmed();
    if (!saved.isEmpty())
        return saved;
    // First run: the first word of the Windows/Unix user name, so creating a room needs no form.
    const QString user = qEnvironmentVariable("USERNAME", qEnvironmentVariable("USER")).section(QLatin1Char(' '), 0, 0);
    return user.isEmpty() ? QStringLiteral("Guest") : user.left(32);
}

QString RoomClient::customServer() const
{
    return QSettings().value(QStringLiteral("room/customServer")).toString();
}

void RoomClient::setSavedName(const QString &name)
{
    QSettings().setValue(QStringLiteral("room/name"), name.trimmed().left(32));
    emit savedChanged();
}

void RoomClient::setCustomServer(const QString &server)
{
    QSettings().setValue(QStringLiteral("room/customServer"), serverUrlFrom(server));
    emit savedChanged();
}

QVariantMap RoomClient::policy() const
{
    QVariantMap p;
    p[QStringLiteral("controls")] = hostOnly() ? QStringLiteral("host") : QStringLiteral("all");
    p[QStringLiteral("waitMode")] = waitForAll() ? QStringLiteral("wait") : QStringLiteral("nowait");
    return p;
}

QString RoomClient::prettyCode() const
{
    return m_serverUrl.isEmpty() ? RelayCrypto::prettyCode(m_roomCode) : m_roomCode;
}

QString RoomClient::inviteText() const
{
    if (m_roomCode.isEmpty())
        return {};
    const QString code = m_serverUrl.isEmpty()
                             ? prettyCode()
                             : QStringLiteral("couchsync://join/%1/%2").arg(hostPortOf(m_serverUrl), m_roomCode);
    return QStringLiteral("Watch with me on CouchSync! Room code: %1").arg(code);
}

void RoomClient::copyText(const QString &text)
{
    if (QClipboard *cb = QGuiApplication::clipboard())
        cb->setText(text);
}

QString RoomClient::clipboardInvite() const
{
    const QClipboard *cb = QGuiApplication::clipboard();
    const QString text = cb ? cb->text().left(400) : QString();
    if (!text.contains(QLatin1String("couchsync"), Qt::CaseInsensitive))
        return {};
    static const QRegularExpression re(QStringLiteral("\\b([2-9A-HJ-NP-Z]{5}-[2-9A-HJ-NP-Z]{5})\\b"));
    return re.match(text).captured(1);
}

// ---- connection lifecycle -------------------------------------------------------

void RoomClient::createRoom()
{
    startWith(customServer(), savedName(), QString(), QString());
}

bool RoomClient::joinRoom(const QString &invite)
{
    static const QRegularExpression link(QStringLiteral("couchsync://join/([^/\\s]+)/([0-9A-Z]+)"),
                                         QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression inText(QStringLiteral("\\b([2-9A-HJ-NP-Z]{5}-[2-9A-HJ-NP-Z]{5})\\b"),
                                           QRegularExpression::CaseInsensitiveOption);
    if (const auto m = link.match(invite); m.hasMatch()) {
        const QString host = m.captured(1);
        const QString name = host.section(QLatin1Char(':'), 0, 0);
        const bool local = name == QLatin1String("localhost") || name == QLatin1String("127.0.0.1");
        startWith(QStringLiteral("%1://%2/ws").arg(local ? QStringLiteral("ws") : QStringLiteral("wss"), host),
                  savedName(), m.captured(2).toUpper(), QString());
        return true;
    }
    QString code = RelayCrypto::normalizeCode(invite);
    if (code.isEmpty())
        code = RelayCrypto::normalizeCode(inText.match(invite).captured(1));
    if (!code.isEmpty() && RelayConn::isKnownRelay(code)) {
        startWith(QString(), savedName(), code, QString());
        return true;
    }
    // Room servers use 8-character codes.
    const QString plain = invite.trimmed().toUpper();
    if (plain.size() == 8 && !customServer().isEmpty()) {
        startWith(customServer(), savedName(), plain, QString());
        return true;
    }
    return false;
}

void RoomClient::startWith(const QString &serverUrl, const QString &name, const QString &code, const QString &password)
{
    if (m_connecting || m_inRoom)
        return;
    m_serverUrl = serverUrl.trimmed();
    m_helloName = name.trimmed();
    m_helloRoom = code.trimmed().toUpper();
    if (m_serverUrl.isEmpty() && !m_helloRoom.isEmpty())
        m_helloRoom = RelayCrypto::normalizeCode(m_helloRoom);
    m_helloPassword = password;
    m_connecting = true;
    emit connectingChanged();
    syncLog(QStringLiteral("connecting to %1 as '%2' (%3)")
                .arg(m_serverUrl.isEmpty() ? QStringLiteral("relay") : m_serverUrl, m_helloName,
                     m_helloRoom.isEmpty() ? QStringLiteral("create") : QStringLiteral("join ") + m_helloRoom));
    openConn();
}

void RoomClient::openConn()
{
    m_fatalHandled = false;
    const auto attach = [this](RoomConn *conn) {
        m_conn = conn;
        connect(conn, &RoomConn::opened, this, &RoomClient::onOpened);
        connect(conn, &RoomConn::closed, this, &RoomClient::onClosed);
        connect(conn, &RoomConn::textReceived, this, &RoomClient::onText);
    };
    if (!m_serverUrl.isEmpty()) {
        auto *c = new WsConn(this);
        attach(c);
        c->open(QUrl(m_serverUrl));
    } else if (m_helloRoom.isEmpty()) {
        auto *c = new RelayHostConn(this);
        attach(c);
        connect(c, &RelayHostConn::linkChanged, this, &RoomClient::setLinkUp);
        c->open();
    } else {
        auto *c = new RelayConn(this);
        attach(c);
        connect(c, &RelayConn::linkChanged, this, &RoomClient::setLinkUp);
        c->open(m_helloRoom);
    }
}

void RoomClient::setLinkUp(bool up)
{
    if (m_linkUp == up)
        return;
    m_linkUp = up;
    emit onlineChanged();
}

// The connection dropped mid-movie. Playback carries on against the clock we already have while we
// try to get back in; only after kReconnectForMs does the user lose the room.
void RoomClient::tryReconnect()
{
    if (!m_inRoom)
        return;
    syncLog(QStringLiteral("reconnecting to room %1").arg(m_roomCode));
    m_helloRoom = m_roomCode;
    openConn();
}

void RoomClient::leave()
{
    if (!m_connecting && !m_inRoom)
        return;
    syncLog(QStringLiteral("leaving room %1").arg(m_roomCode));
    cleanup(true);
}

void RoomClient::cleanup(bool emitLeft)
{
    if (m_conn) {
        m_conn->shutdown(); // disconnects its signals; deletes itself
        m_conn = nullptr;
    }
    m_pingTimer.stop();
    m_reconnectTimer.stop();
    m_reconnecting = false;
    m_linkUp = true;
    const bool wasInRoom = m_inRoom;
    const bool wasConnecting = m_connecting;
    m_inRoom = false;
    m_connecting = false;
    m_roomCode.clear();
    m_memberId.clear();
    m_isHost = false;
    m_members.clear();
    m_media.clear();
    m_waitingIds.clear();
    m_waitingNames.clear();
    m_state.reset();
    m_clock.reset();
    m_pings.reset();
    m_sendRate.reset();
    m_pingHeld = false;
    m_pingCount = 0;
    if (wasConnecting)
        emit connectingChanged();
    if (wasInRoom)
        emit connectedChanged();
    emit onlineChanged();
    emit roomChanged();
    emit membersChanged();
    emit policyChanged();
    emit mediaChanged();
    emit waitingChanged();
    emit clockChanged();
    if (emitLeft && (wasInRoom || wasConnecting))
        emit left();
}

void RoomClient::onOpened()
{
    QJsonObject hello{
        {QStringLiteral("type"), QStringLiteral("hello")},
        {QStringLiteral("protocol"), kProtocol},
        {QStringLiteral("client"), QStringLiteral("couchsync/" COUCHSYNC_VERSION_STR)},
        {QStringLiteral("name"), m_helloName},
        {QStringLiteral("room"), m_helloRoom.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(m_helloRoom)},
    };
    if (!m_helloPassword.isEmpty())
        hello.insert(QStringLiteral("password"), m_helloPassword);
    send(hello);
}

void RoomClient::onClosed(const QString &reason)
{
    syncLog(QStringLiteral("connection closed: %1").arg(reason));
    if (m_inRoom && !m_fatalHandled) {
        const double now = couchsync::steadyNowMs();
        if (!m_reconnecting) {
            m_reconnecting = true;
            m_reconnectUntil = now + kReconnectForMs;
            emit onlineChanged();
        }
        if (now < m_reconnectUntil) {
            m_pingTimer.stop();
            if (m_conn)
                m_conn->shutdown();
            m_conn = nullptr;
            m_reconnectTimer.start(kReconnectEveryMs);
            return;
        }
        emit errorOccurred(QStringLiteral("disconnected"), QStringLiteral("Disconnected from the room: %1").arg(reason));
    } else if (m_connecting && !m_fatalHandled) {
        emit errorOccurred(QStringLiteral("connect_failed"), QStringLiteral("Couldn't connect: %1").arg(reason));
    }
    cleanup(true);
}

void RoomClient::send(const QJsonObject &obj)
{
    if (m_conn && m_conn->isOpen()) {
        m_sendRate.note(couchsync::steadyNowMs());
        m_conn->sendText(QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)));
    }
}

// ---- incoming ---------------------------------------------------------------------

void RoomClient::onText(const QString &text)
{
    const QJsonDocument doc = QJsonDocument::fromJson(text.toUtf8());
    if (!doc.isObject())
        return;
    const QJsonObject o = doc.object();
    const QString type = o.value(QStringLiteral("type")).toString();
    if (type == QLatin1String("welcome")) {
        handleWelcome(o);
    } else if (type == QLatin1String("state")) {
        handleState(o, false);
    } else if (type == QLatin1String("members")) {
        handleMembers(o.value(QStringLiteral("members")).toArray());
    } else if (type == QLatin1String("pong")) {
        handlePong(o);
    } else if (type == QLatin1String("error")) {
        handleError(o);
    } else if (type == QLatin1String("chat")) {
        const QString from = o.value(QStringLiteral("from")).toString();
        syncLog(QStringLiteral("chat from %1: %2")
                    .arg(o.value(QStringLiteral("name")).toString(), o.value(QStringLiteral("text")).toString()));
        emit chatReceived(o.value(QStringLiteral("name")).toString(), o.value(QStringLiteral("text")).toString(),
                          from == m_memberId, o.value(QStringLiteral("serverTime")).toDouble());
    }
}

void RoomClient::handleWelcome(const QJsonObject &o)
{
    m_memberId = o.value(QStringLiteral("memberId")).toString();
    m_roomCode = o.value(QStringLiteral("room")).toString();
    const bool again = m_inRoom;
    m_connecting = false;
    m_inRoom = true;
    m_reconnecting = false;
    m_linkUp = true;
    m_state.reset(); // the welcome state always counts, whatever its seq
    m_clock.reset();
    emit onlineChanged();
    syncLog(QStringLiteral("welcome: member=%1 room=%2 serverTime=%3")
                .arg(m_memberId, m_roomCode)
                .arg(o.value(QStringLiteral("serverTime")).toDouble(), 0, 'f', 1));
    emit connectingChanged();
    emit connectedChanged();
    emit roomChanged();
    handleMembers(o.value(QStringLiteral("members")).toArray());
    handleState(o.value(QStringLiteral("state")).toObject(), true);
    emit joined(again);

    // Ping schedule (couchsync::PingSchedule): burst, catch-up until the clock is ready, then steady.
    m_pings.reset();
    m_pingCount = 0;
    m_pingTimer.start(couchsync::PingSchedule::kBurstMs);
}

void RoomClient::handleMembers(const QJsonArray &arr)
{
    QVariantList list;
    bool host = false;
    for (const QJsonValue &v : arr) {
        const QJsonObject m = v.toObject();
        QVariantMap e;
        const QString id = m.value(QStringLiteral("id")).toString();
        e[QStringLiteral("id")] = id;
        e[QStringLiteral("name")] = m.value(QStringLiteral("name")).toString();
        e[QStringLiteral("host")] = m.value(QStringLiteral("host")).toBool();
        e[QStringLiteral("state")] = m.value(QStringLiteral("state")).toString();
        e[QStringLiteral("driftMs")] = m.value(QStringLiteral("drift")).toDouble() * 1000.0;
        e[QStringLiteral("isMe")] = (id == m_memberId);
        if (id == m_memberId)
            host = m.value(QStringLiteral("host")).toBool();
        list.append(e);
    }
    m_members = list;
    const bool hostChanged = (host != m_isHost);
    m_isHost = host;
    updateWaitingNames();
    emit membersChanged();
    if (hostChanged)
        syncLog(QStringLiteral("host status: %1").arg(host ? QStringLiteral("host") : QStringLiteral("member")));
    syncLog(QStringLiteral("members: %1").arg(
        [&] {
            QStringList names;
            for (const QVariant &v : list) {
                const QVariantMap m = v.toMap();
                names << QStringLiteral("%1%2(%3)").arg(m.value("name").toString(), m.value("host").toBool() ? QStringLiteral("*") : QString(),
                                                        m.value("state").toString());
            }
            return names.join(QLatin1String(", "));
        }()));
}

QString RoomClient::nameOf(const QString &id) const
{
    for (const QVariant &v : m_members) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id)
            return m.value(QStringLiteral("name")).toString();
    }
    return QStringLiteral("Someone");
}

void RoomClient::updateWaitingNames()
{
    QStringList names;
    for (const QString &id : std::as_const(m_waitingIds))
        names << (id == m_memberId ? QStringLiteral("you") : nameOf(id));
    if (names != m_waitingNames) {
        m_waitingNames = names;
        emit waitingChanged();
    }
}

void RoomClient::handleState(const QJsonObject &o, bool fromWelcome)
{
    couchsync::RoomState st;
    st.seq = static_cast<std::int64_t>(o.value(QStringLiteral("seq")).toDouble());
    if (m_state && st.seq <= m_state->seq)
        return;
    st.playing = o.value(QStringLiteral("playing")).toBool();
    st.position = o.value(QStringLiteral("position")).toDouble();
    st.serverTime = o.value(QStringLiteral("serverTime")).toDouble();
    st.rate = o.value(QStringLiteral("rate")).toDouble(1.0);
    st.autoPaused = o.value(QStringLiteral("autoPaused")).toBool();
    const QJsonObject pol = o.value(QStringLiteral("policy")).toObject();
    st.hostOnlyControls = pol.value(QStringLiteral("controls")).toString() == QLatin1String("host");
    st.waitMode = pol.value(QStringLiteral("waitMode")).toString() == QLatin1String("nowait")
                      ? couchsync::WaitMode::NoWait
                      : couchsync::WaitMode::Wait;

    const std::optional<couchsync::RoomState> prev = m_state;
    m_state = st;

    // Media.
    QVariantMap media;
    const QJsonValue mv = o.value(QStringLiteral("media"));
    if (mv.isObject()) {
        media[QStringLiteral("title")] = mv.toObject().value(QStringLiteral("title")).toString();
        media[QStringLiteral("duration")] = mv.toObject().value(QStringLiteral("duration")).toDouble();
    }
    const bool mediaDiff = (media != m_media);
    m_media = media;

    // Waiting list.
    QStringList waiting;
    for (const QJsonValue &v : o.value(QStringLiteral("waitingFor")).toArray())
        waiting << v.toString();
    const bool waitingDiff = (waiting != m_waitingIds);
    m_waitingIds = waiting;
    updateWaitingNames();

    syncLog(QStringLiteral("state seq=%1 playing=%2 pos=%3 serverTime=%4 autoPaused=%5 waiting=%6")
                .arg(st.seq)
                .arg(st.playing)
                .arg(st.position, 0, 'f', 3)
                .arg(st.serverTime, 0, 'f', 1)
                .arg(st.autoPaused)
                .arg(m_waitingNames.join(QLatin1Char(','))));

    if (!prev || prev->hostOnlyControls != st.hostOnlyControls || prev->waitMode != st.waitMode)
        emit policyChanged();
    if (mediaDiff)
        emit mediaChanged();
    if (waitingDiff || !prev || prev->autoPaused != st.autoPaused)
        emit waitingChanged();

    // Toasts for the cause (other people's actions only).
    if (!fromWelcome) {
        const QJsonObject cause = o.value(QStringLiteral("cause")).toObject();
        const QString ctype = cause.value(QStringLiteral("type")).toString();
        const QString by = cause.value(QStringLiteral("by")).toString();
        const bool mine = (by == m_memberId);
        const QString who = nameOf(by);
        // The server repeats the last cause when only waitingFor changed: announce an action once.
        const bool repeat = prev && prev->playing == st.playing && prev->position == st.position
                            && prev->serverTime == st.serverTime && ctype != QLatin1String("policy");
        if (!mine && !by.isEmpty() && !repeat) {
            if (ctype == QLatin1String("play"))
                emit toast(QStringLiteral("%1 resumed").arg(who));
            else if (ctype == QLatin1String("pause"))
                emit toast(QStringLiteral("%1 paused").arg(who));
            else if (ctype == QLatin1String("seek"))
                emit toast(QStringLiteral("%1 seeked to %2").arg(who, fmtTime(st.position)));
            else if (ctype == QLatin1String("policy"))
                emit toast(QStringLiteral("%1 changed room settings").arg(who));
            else if (ctype == QLatin1String("media"))
                emit toast(QStringLiteral("%1 loaded %2").arg(who, media.value(QStringLiteral("title")).toString()));
        }
        if (st.autoPaused && !m_waitingNames.isEmpty() && waitingDiff)
            emit toast(QStringLiteral("Waiting for %1…").arg(m_waitingNames.join(QLatin1String(", "))));
    }

    emit stateChanged();
}

void RoomClient::handleError(const QJsonObject &o)
{
    const QString code = o.value(QStringLiteral("code")).toString();
    const QString message = o.value(QStringLiteral("message")).toString();
    syncLog(QStringLiteral("error from server: %1 (%2)").arg(code, message));
    if (code == QLatin1String("not_allowed")) {
        emit notAllowed();
        emit toast(message.isEmpty() ? QStringLiteral("Only the host can do that") : message);
        return;
    }
    // A restarting server or a host that isn't back yet: keep trying until the deadline.
    if (m_reconnecting && code == QLatin1String("room_not_found"))
        return;
    // Everything else is fatal and followed by a close from the server.
    m_fatalHandled = true;
    emit errorOccurred(code, message.isEmpty() ? code : message);
    cleanup(true);
}

// ---- clock sync -------------------------------------------------------------------

void RoomClient::sendPing()
{
    if (!m_inRoom)
        return;
    if (!m_pings.mayPing() || !m_sendRate.pingAllowed(couchsync::steadyNowMs())) {  // see PingSchedule::mayPing
        m_pingHeld = true;
        m_pingTimer.start(couchsync::PingSchedule::kBurstMs);
        return;
    }
    m_pingHeld = false;
    send(QJsonObject{{QStringLiteral("type"), QStringLiteral("ping")}, {QStringLiteral("t0"), couchsync::steadyNowMs()}});
    const bool wasReady = clockReady();
    m_pingTimer.start(m_pings.onPingSent(m_clock));
    if (m_pings.takeExhaustedWarning())
        syncLog(QStringLiteral("warning: clock estimate not ready after %1 extra pings (rtt=%2 ms); using it anyway")
                    .arg(couchsync::PingSchedule::kMaxCatchUp)
                    .arg(m_clock.rtt(), 0, 'f', 1));
    if (!wasReady && clockReady())
        emit clockChanged();
}

void RoomClient::handlePong(const QJsonObject &o)
{
    handlePongSample(o);
    if (m_pingHeld && m_pings.mayPing()) {  // the stall is over: don't wait for the retry timer
        m_pingTimer.stop();
        sendPing();
    }
}

void RoomClient::handlePongSample(const QJsonObject &o)
{
    m_pings.pongReceived();
    const double t3 = couchsync::steadyNowMs();
    const double t0 = o.value(QStringLiteral("t0")).toDouble();
    const double t1 = o.value(QStringLiteral("t1")).toDouble();
    const double t2 = o.value(QStringLiteral("t2")).toDouble();
    if (!m_clock.addSample(t0, t1, t2, t3))
        return;
    ++m_pingCount;
    syncLog(QStringLiteral("clock: offset=%1 ms rtt=%2 ms samples=%3 (n=%4) ready=%5")
                .arg(m_clock.offset(), 0, 'f', 1)
                .arg(m_clock.rtt(), 0, 'f', 1)
                .arg(m_clock.sampleCount())
                .arg(m_pingCount)
                .arg(clockReady()));
    emit clockChanged();
    // Spike follow-up: an extra ping soon, unless the next one is due sooner anyway.
    const double rtt = (t3 - t0) - (t2 - t1);
    if (const auto d = m_pings.onPong(m_clock, rtt, t3)) {
        if (!m_pingTimer.isActive() || m_pingTimer.remainingTime() > *d)
            m_pingTimer.start(*d);
    }
}

// ---- outgoing ---------------------------------------------------------------------

void RoomClient::sendChat(const QString &text)
{
    if (!m_inRoom || text.isEmpty())
        return;
    send(QJsonObject{{QStringLiteral("type"), QStringLiteral("chat")}, {QStringLiteral("text"), text.left(500)}});
}

void RoomClient::sendPlay()
{
    send(QJsonObject{{QStringLiteral("type"), QStringLiteral("intent.play")}});
}

void RoomClient::sendPause(double position)
{
    send(QJsonObject{{QStringLiteral("type"), QStringLiteral("intent.pause")}, {QStringLiteral("position"), position}});
}

void RoomClient::sendSeek(double position)
{
    send(QJsonObject{{QStringLiteral("type"), QStringLiteral("intent.seek")}, {QStringLiteral("position"), position}});
}

void RoomClient::sendMediaSet(const QString &title, double duration)
{
    syncLog(QStringLiteral("media.set '%1' duration=%2").arg(title).arg(duration, 0, 'f', 1));
    send(QJsonObject{{QStringLiteral("type"), QStringLiteral("media.set")},
                     {QStringLiteral("title"), title.left(512)},
                     {QStringLiteral("duration"), duration}});
}

void RoomClient::setHostOnly(bool hostOnly)
{
    send(QJsonObject{{QStringLiteral("type"), QStringLiteral("intent.setPolicy")},
                     {QStringLiteral("controls"), hostOnly ? QStringLiteral("host") : QStringLiteral("all")}});
}

void RoomClient::setWaitForAll(bool wait)
{
    send(QJsonObject{{QStringLiteral("type"), QStringLiteral("intent.setPolicy")},
                     {QStringLiteral("waitMode"), wait ? QStringLiteral("wait") : QStringLiteral("nowait")}});
}

void RoomClient::sendStatus(bool ready, double localPos, double driftS)
{
    send(QJsonObject{{QStringLiteral("type"), QStringLiteral("status")},
                     {QStringLiteral("state"), ready ? QStringLiteral("ready") : QStringLiteral("waiting")},
                     {QStringLiteral("localPos"), localPos},
                     {QStringLiteral("drift"), driftS}});
}
