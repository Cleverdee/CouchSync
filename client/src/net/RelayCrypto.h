// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QString>

#include <optional>

// Invite codes and end-to-end encryption for relay rooms (docs/PROTOCOL.md, "Relay rooms").
//
// The relays are public MQTT brokers that anybody can listen on, so nothing readable ever goes
// through them. Everything is derived from the invite code, which only travels between friends:
//   master = PBKDF2-HMAC-SHA256(code, 100 000 rounds)
//   topic / encryption key / MAC key = HMAC-SHA256(master, label)
// A message is nonce(16) | ciphertext | tag(16): HMAC-SHA256 in counter mode, then an HMAC over the
// topic, nonce and ciphertext (encrypt-then-MAC). Built from Qt's primitives only.
class RelayCrypto
{
public:
    static constexpr int kCodeLen = 10;
    static constexpr int kRelaySlots = 8;

    explicit RelayCrypto(const QString &code);

    const QString &topic() const { return m_topic; }
    QByteArray seal(const QString &topic, const QByteArray &plain) const;
    std::optional<QByteArray> open(const QString &topic, const QByteArray &sealed) const;

    // A fresh random code whose first character names relay `slot`.
    static QString makeCode(int slot);
    static int relaySlot(const QString &code);
    // "abcde-fghij", "ABCDE FGHIJ", ... -> "ABCDEFGHIJ"; empty if it can't be a relay code.
    static QString normalizeCode(const QString &text);
    static QString prettyCode(const QString &code);  // "ABCDE-FGHIJ"

    static QByteArray randomBytes(int n);
    static QString randomId() { return QString::fromLatin1(randomBytes(8).toHex()); }

private:
    QByteArray keystreamXor(const QByteArray &nonce, const QByteArray &data) const;
    QByteArray tag(const QString &topic, const QByteArray &nonce, const QByteArray &cipher) const;

    QString m_topic;
    QByteArray m_encKey;
    QByteArray m_macKey;
};
