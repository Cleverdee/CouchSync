// SPDX-License-Identifier: GPL-3.0-or-later
// The in-app room (Room) and relay encryption/invite codes (RelayCrypto). No network.
#include "RelayCrypto.h"
#include "ReplayWindow.h"
#include "Room.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QThread>

#include <cstdio>

static int g_failures = 0;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            ++g_failures;                                                 \
            std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        }                                                                 \
    } while (0)

namespace {

struct Inbox {
    QList<QJsonObject> all;
    Room::Send send() { return [this](const QJsonObject &o) { all.append(o); }; }
    QJsonObject last(const char *type) const
    {
        for (auto it = all.crbegin(); it != all.crend(); ++it)
            if (it->value("type").toString() == QLatin1String(type))
                return *it;
        return {};
    }
};

double g_now = 1'000'000;

void spin(int ms)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        QThread::msleep(1);
    }
}

void testRoom()
{
    Room room(QStringLiteral("CODE"), [] { return g_now; }, 350);
    Inbox host, guest;
    const QString h = room.join(QStringLiteral("Ali"), host.send());
    const QString g = room.join(QStringLiteral("ali"), guest.send());
    CHECK(!h.isEmpty() && !g.isEmpty() && h != g);
    CHECK(guest.last("welcome").value("memberId").toString() == g);
    CHECK(guest.last("welcome").value("members").toArray().at(1).toObject().value("name").toString() == QLatin1String("ali (2)"));

    // Only the host sets the media; it resets the room.
    room.receive(g, {{"type", "media.set"}, {"title", "x"}, {"duration", 100}});
    CHECK(guest.last("error").value("code").toString() == QLatin1String("not_allowed"));
    room.receive(h, {{"type", "media.set"}, {"title", "film.mkv"}, {"duration", 100}});
    CHECK(guest.last("state").value("media").toObject().value("duration").toDouble() == 100);

    // Play is scheduled ahead; the position runs from the scheduled start.
    room.receive(g, {{"type", "intent.play"}});
    CHECK(host.last("state").value("playing").toBool());
    CHECK(host.last("state").value("serverTime").toDouble() == g_now + 350);
    g_now += 10'350;
    room.receive(h, {{"type", "intent.play"}});
    CHECK(host.last("state").value("position").toDouble() == 10);

    // Seeks are clamped to the film; junk is ignored.
    room.receive(g, {{"type", "intent.seek"}, {"position", 500}});
    CHECK(host.last("state").value("position").toDouble() == 100);
    const int seq = host.last("state").value("seq").toInt();
    room.receive(g, {{"type", "intent.seek"}, {"position", "soon"}});
    room.receive(g, {{"type", "nonsense"}});
    CHECK(room.snapshot().value("seq").toInt() == seq);

    // Host-only controls.
    room.receive(h, {{"type", "intent.setPolicy"}, {"controls", "host"}});
    guest.all.clear();
    room.receive(g, {{"type", "intent.pause"}, {"position", 5}});
    CHECK(!guest.last("error").isEmpty() && guest.last("state").isEmpty());
    room.receive(h, {{"type", "intent.setPolicy"}, {"controls", "all"}});

    // Somebody buffers: the room pauses after a moment and resumes when they're back.
    room.receive(g, {{"type", "status"}, {"state", "waiting"}, {"localPos", 1}, {"drift", 0}});
    CHECK(room.snapshot().value("playing").toBool());
    spin(Room::kAutoPauseAfterMs + 150);
    CHECK(room.snapshot().value("autoPaused").toBool() && !room.snapshot().value("playing").toBool());
    room.receive(g, {{"type", "status"}, {"state", "ready"}, {"localPos", 1}, {"drift", 0}});
    CHECK(room.snapshot().value("playing").toBool());
    CHECK(room.snapshot().value("serverTime").toDouble() == g_now + Room::kAutoResumeDelayMs);

    // Leaving while waiting must not leave a timer behind.
    room.receive(g, {{"type", "status"}, {"state", "waiting"}, {"localPos", 1}, {"drift", 0}});
    room.leave(g);
    spin(Room::kAutoPauseAfterMs + 150);
    CHECK(room.snapshot().value("playing").toBool() && room.size() == 1);

    for (int i = 1; i < Room::kMaxMembers; ++i)
        CHECK(!room.join(QStringLiteral("x"), guest.send()).isEmpty());
    CHECK(room.join(QStringLiteral("x"), guest.send()).isEmpty());
    CHECK(guest.last("error").value("code").toString() == QLatin1String("room_full"));
}

void testCrypto()
{
    const QString code = RelayCrypto::makeCode(2);
    CHECK(code.size() == RelayCrypto::kCodeLen && RelayCrypto::relaySlot(code) == 2);
    CHECK(RelayCrypto::normalizeCode(RelayCrypto::prettyCode(code).toLower()) == code);
    CHECK(RelayCrypto::normalizeCode(QStringLiteral("HELLO-WORLD")).isEmpty()); // O and I are not in the alphabet
    CHECK(RelayCrypto::normalizeCode(QStringLiteral("ABC")).isEmpty());

    const RelayCrypto a(code), b(code), other(RelayCrypto::makeCode(2));
    CHECK(a.topic() == b.topic() && a.topic() != other.topic());
    CHECK(!a.topic().contains(code));

    const QString topic = a.topic() + QStringLiteral("/h");
    const QByteArray text = QByteArray(200, 'x') + "secret";
    const QByteArray sealed = a.seal(topic, text);
    CHECK(!sealed.contains("secret") && a.seal(topic, text) != sealed);
    CHECK(b.open(topic, sealed) == text);
    CHECK(!b.open(a.topic() + QStringLiteral("/c/1"), sealed)); // can't be replayed on another topic
    CHECK(!other.open(topic, sealed));
    CHECK(!b.open(topic, "short"));
    for (qsizetype i = 0; i < sealed.size(); i += 7) {
        QByteArray bad = sealed;
        bad[i] = static_cast<char>(bad[i] ^ 1);
        CHECK(!b.open(topic, bad));
    }
}

void testReplayWindow()
{
    ReplayWindow w;
    CHECK(w.accept(1, "hello"));
    CHECK(!w.accept(1, "hello"));  // the copy from another relay
    CHECK(w.accept(3, "status"));
    CHECK(!w.accept(2, "status"));  // late and out of date
    CHECK(w.accept(5, "intent.play"));
    CHECK(!w.accept(4, "intent.pause"));
    CHECK(w.accept(8, "status"));
    CHECK(w.accept(6, "chat") && w.accept(7, "intent.setPolicy"));  // late but still wanted
    CHECK(!w.accept(6, "chat"));
    CHECK(w.accept(100, "chat") && w.accept(37, "chat") && !w.accept(36, "chat"));  // too old to tell
    CHECK(!w.accept(37, "chat") && !w.accept(0, "chat") && !w.accept(-5, "chat"));
    CHECK(w.accept(1000, "chat") && !w.accept(100, "chat"));
}

}  // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    testRoom();
    testCrypto();
    testReplayWindow();
    std::printf(g_failures ? "%d FAILED\n" : "ok\n", g_failures);
    return g_failures ? 1 : 0;
}
