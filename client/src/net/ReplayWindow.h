// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>
#include <QString>

// Decides which numbered messages of a session to take. Every message travels through several relays,
// so copies arrive, sometimes seconds late and out of order. Each number counts once, and a late
// message is dropped when a newer one of its kind has already been seen.
class ReplayWindow
{
public:
    bool accept(double number, const QString &type)
    {
        const auto n = static_cast<qint64>(number);
        if (n <= 0 || n <= m_top - kSize)
            return false;
        if (n > m_top) {
            const qint64 shift = n - m_top;
            m_seen = shift >= kSize ? 0 : m_seen << shift;
            m_top = n;
        }
        const quint64 bit = quint64(1) << (m_top - n);
        if (m_seen & bit)
            return false;
        m_seen |= bit;

        // These stand on their own, so order doesn't matter.
        if (type == QLatin1String("chat") || type == QLatin1String("ping") || type == QLatin1String("pong")
            || type == QLatin1String("error"))
            return true;
        const bool command = type == QLatin1String("intent.play") || type == QLatin1String("intent.pause")
                             || type == QLatin1String("intent.seek");
        qint64 &latest = m_latest[command ? QStringLiteral("playback") : type];
        if (n < latest)
            return false;
        latest = n;
        return true;
    }

private:
    static constexpr qint64 kSize = 64;
    qint64 m_top = 0;
    quint64 m_seen = 0;
    QHash<QString, qint64> m_latest;
};
