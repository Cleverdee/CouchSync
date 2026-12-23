// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QString>

// One connection to a room, carrying the JSON messages of docs/PROTOCOL.md. RoomClient doesn't
// care what is underneath: a room server (WsConn), a friend's app through a relay (RelayConn), or
// the room hosted inside this very app (LocalConn).
//
// Lifetime: call shutdown() instead of deleting; it disconnects all signals and the object
// deletes itself once its goodbye is flushed.
class RoomConn : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    virtual void sendText(const QString &text) = 0;
    virtual bool isOpen() const = 0;
    virtual void shutdown() = 0;

signals:
    void opened();
    void textReceived(const QString &text);
    // Emitted once when the connection fails or ends (not after shutdown()).
    void closed(const QString &reason);
};
