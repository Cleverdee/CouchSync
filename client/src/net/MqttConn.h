// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QObject>
#include <QSslSocket>
#include <QString>
#include <QTimer>

// Minimal MQTT 3.1.1 client over TLS: connect, subscribe, publish and receive at QoS 0, keepalive.
// That is all a relay room needs, and it saves a dependency (Qt MQTT is a separate add-on).
class MqttConn : public QObject
{
    Q_OBJECT
public:
    explicit MqttConn(QObject *parent = nullptr);

    void open(const QString &host, quint16 port, quint16 localProxy = 0);
    void subscribe(const QString &topic);
    void publish(const QString &topic, const QByteArray &payload);
    bool isOpen() const { return m_open; }
    // Flushes, disconnects all signals and deletes itself.
    void shutdown();

signals:
    void opened();      // CONNACK received
    void subscribed();  // SUBACK received
    void message(const QString &topic, const QByteArray &payload);
    void closed(const QString &reason);  // once, not after shutdown()

private:
    void packet(quint8 header, const QByteArray &body);
    void onEncrypted();
    void onReadyRead();
    void handle(quint8 header, const QByteArray &body);
    void onKeepAlive();
    void finish(const QString &reason);

    QSslSocket m_sock;
    QTimer m_keepAlive;
    QTimer m_connectTimeout;
    QByteArray m_buf;
    bool m_open = false;
    bool m_finished = false;
    bool m_pingPending = false;
};
