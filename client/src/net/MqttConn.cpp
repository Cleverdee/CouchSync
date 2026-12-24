// SPDX-License-Identifier: GPL-3.0-or-later
#include "MqttConn.h"

#include "RelayCrypto.h"

namespace {

constexpr int kKeepAliveMs = 10'000;
constexpr int kKeepAliveHeaderS = 30;
constexpr int kConnectTimeoutMs = 10'000;
constexpr qsizetype kMaxPacket = 64 * 1024;
constexpr qint64 kMaxBacklog = 16 * 1024;

QByteArray mqttString(const QByteArray &s)
{
    QByteArray out;
    out += static_cast<char>(s.size() >> 8);
    out += static_cast<char>(s.size() & 0xff);
    return out + s;
}

}  // namespace

MqttConn::MqttConn(QObject *parent) : QObject(parent)
{
    connect(&m_sock, &QSslSocket::encrypted, this, &MqttConn::onEncrypted);
    connect(&m_sock, &QIODevice::readyRead, this, &MqttConn::onReadyRead);
    connect(&m_sock, &QAbstractSocket::errorOccurred, this, [this] { finish(m_sock.errorString()); });
    connect(&m_sock, &QAbstractSocket::disconnected, this, [this] { finish(QStringLiteral("connection closed")); });
    m_keepAlive.setInterval(kKeepAliveMs);
    connect(&m_keepAlive, &QTimer::timeout, this, &MqttConn::onKeepAlive);
    m_connectTimeout.setSingleShot(true);
    connect(&m_connectTimeout, &QTimer::timeout, this, [this] { finish(QStringLiteral("connection timed out")); });
}

void MqttConn::open(const QString &host, quint16 port, quint16 localProxy)
{
    m_connectTimeout.start(kConnectTimeoutMs);
    if (localProxy > 0)
        m_sock.connectToHostEncrypted(QStringLiteral("127.0.0.1"), localProxy, host);
    else
        m_sock.connectToHostEncrypted(host, port);
}

void MqttConn::onEncrypted()
{
    m_sock.setSocketOption(QAbstractSocket::LowDelayOption, 1);
    QByteArray body = mqttString("MQTT");
    body += '\x04';  // protocol level 3.1.1
    body += '\x02';  // clean session
    body += '\0';
    body += static_cast<char>(kKeepAliveHeaderS);
    body += mqttString("cs" + RelayCrypto::randomBytes(9).toHex());
    packet(0x10, body);
}

void MqttConn::subscribe(const QString &topic)
{
    QByteArray body("\x00\x01", 2);
    body += mqttString(topic.toUtf8());
    body += '\0';  // QoS 0
    packet(0x82, body);
}

void MqttConn::publish(const QString &topic, const QByteArray &payload)
{
    // On a stalled connection, old messages would only delay the new ones: another relay has them.
    if (m_open && m_sock.bytesToWrite() + m_sock.encryptedBytesToWrite() < kMaxBacklog)
        packet(0x30, mqttString(topic.toUtf8()) + payload);
}

void MqttConn::packet(quint8 header, const QByteArray &body)
{
    QByteArray out(1, static_cast<char>(header));
    qsizetype len = body.size();
    do {
        quint8 b = len & 0x7f;
        len >>= 7;
        if (len > 0)
            b |= 0x80;
        out += static_cast<char>(b);
    } while (len > 0);
    m_sock.write(out + body);
}

void MqttConn::onReadyRead()
{
    m_buf += m_sock.readAll();
    while (!m_finished && m_buf.size() >= 2) {
        qsizetype len = 0;
        qsizetype i = 1;
        int shift = 0;
        bool complete = false;
        for (; i < m_buf.size() && i <= 4; ++i) {
            const auto b = static_cast<quint8>(m_buf[i]);
            len |= static_cast<qsizetype>(b & 0x7f) << shift;
            shift += 7;
            if (!(b & 0x80)) {
                complete = true;
                ++i;
                break;
            }
        }
        if ((!complete && i > 4) || len > kMaxPacket) {
            finish(QStringLiteral("protocol error"));
            return;
        }
        if (!complete || m_buf.size() < i + len)
            return;
        const auto header = static_cast<quint8>(m_buf[0]);
        const QByteArray body = m_buf.mid(i, len);
        m_buf.remove(0, i + len);
        handle(header, body);
    }
}

void MqttConn::handle(quint8 header, const QByteArray &body)
{
    m_pingPending = false;  // any traffic proves the link is alive
    switch (header >> 4) {
    case 2:  // CONNACK
        if (body.size() < 2 || body[1] != 0) {
            finish(QStringLiteral("refused by the relay"));
            return;
        }
        m_connectTimeout.stop();
        m_open = true;
        m_keepAlive.start();
        emit opened();
        break;
    case 9:  // SUBACK
        if (body.size() >= 3 && static_cast<quint8>(body[2]) == 0x80)
            finish(QStringLiteral("refused by the relay"));
        else
            emit subscribed();
        break;
    case 3: {  // PUBLISH (always QoS 0: that's what we subscribe with)
        if (body.size() < 2)
            return;
        const qsizetype n = (static_cast<quint8>(body[0]) << 8) | static_cast<quint8>(body[1]);
        if (body.size() < 2 + n)
            return;
        emit message(QString::fromUtf8(body.mid(2, n)), body.mid(2 + n));
        break;
    }
    default:
        break;
    }
}

void MqttConn::onKeepAlive()
{
    if (m_pingPending) {
        finish(QStringLiteral("the relay stopped responding"));
        return;
    }
    m_pingPending = true;
    packet(0xc0, {});
}

void MqttConn::finish(const QString &reason)
{
    if (m_finished)
        return;
    m_finished = true;
    m_open = false;
    m_keepAlive.stop();
    m_connectTimeout.stop();
    m_sock.disconnect(this);
    m_sock.abort();
    emit closed(reason);
}

void MqttConn::shutdown()
{
    disconnect();
    m_sock.disconnect(this);
    m_keepAlive.stop();
    m_connectTimeout.stop();
    if (m_open) {
        packet(0xe0, {});  // DISCONNECT
        // Blocks briefly so a goodbye still gets out while the app is quitting.
        m_sock.flush();
        m_sock.waitForBytesWritten(150);
    }
    m_open = false;
    m_finished = true;
    m_sock.abort();
    deleteLater();
}
