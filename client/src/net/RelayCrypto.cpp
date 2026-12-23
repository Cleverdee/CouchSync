// SPDX-License-Identifier: GPL-3.0-or-later
#include "RelayCrypto.h"

#include <QCryptographicHash>
#include <QMessageAuthenticationCode>
#include <QPasswordDigestor>
#include <QRandomGenerator>
#include <QtEndian>

namespace {

constexpr int kNonceLen = 16;
constexpr int kTagLen = 16;
constexpr int kRounds = 100'000;
// No 0/O or 1/I: codes get read out loud.
const QString kAlphabet = QStringLiteral("23456789ABCDEFGHJKLMNPQRSTUVWXYZ");

QByteArray hmac(const QByteArray &key, const QByteArray &data)
{
    return QMessageAuthenticationCode::hash(data, key, QCryptographicHash::Sha256);
}

bool constantTimeEqual(const QByteArray &a, const QByteArray &b)
{
    if (a.size() != b.size())
        return false;
    unsigned char diff = 0;
    for (qsizetype i = 0; i < a.size(); ++i)
        diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    return diff == 0;
}

}  // namespace

RelayCrypto::RelayCrypto(const QString &code)
{
    const QByteArray master = QPasswordDigestor::deriveKeyPbkdf2(
        QCryptographicHash::Sha256, code.toLatin1(), QByteArrayLiteral("couchsync-relay-v1"), kRounds, 32);
    m_topic = QStringLiteral("cs1/") + QString::fromLatin1(hmac(master, "topic").left(16).toHex());
    m_encKey = hmac(master, "enc");
    m_macKey = hmac(master, "mac");
}

QByteArray RelayCrypto::keystreamXor(const QByteArray &nonce, const QByteArray &data) const
{
    QByteArray out = data;
    QByteArray block;
    for (qsizetype i = 0; i < out.size(); ++i) {
        const qsizetype k = i % 32;
        if (k == 0) {
            QByteArray counter(4, 0);
            qToBigEndian(static_cast<quint32>(i / 32), counter.data());
            block = hmac(m_encKey, nonce + counter);
        }
        out[i] = static_cast<char>(out[i] ^ block[k]);
    }
    return out;
}

QByteArray RelayCrypto::tag(const QString &topic, const QByteArray &nonce, const QByteArray &cipher) const
{
    return hmac(m_macKey, topic.toUtf8() + '\0' + nonce + cipher).left(kTagLen);
}

QByteArray RelayCrypto::seal(const QString &topic, const QByteArray &plain) const
{
    const QByteArray nonce = randomBytes(kNonceLen);
    const QByteArray cipher = keystreamXor(nonce, plain);
    return nonce + cipher + tag(topic, nonce, cipher);
}

std::optional<QByteArray> RelayCrypto::open(const QString &topic, const QByteArray &sealed) const
{
    if (sealed.size() < kNonceLen + kTagLen)
        return std::nullopt;
    const QByteArray nonce = sealed.left(kNonceLen);
    const QByteArray cipher = sealed.mid(kNonceLen, sealed.size() - kNonceLen - kTagLen);
    if (!constantTimeEqual(sealed.right(kTagLen), tag(topic, nonce, cipher)))
        return std::nullopt;
    return keystreamXor(nonce, cipher);
}

QString RelayCrypto::makeCode(int slot)
{
    auto *rng = QRandomGenerator::system();
    QString code(1, kAlphabet[slot + kRelaySlots * rng->bounded(static_cast<int>(kAlphabet.size()) / kRelaySlots)]);
    while (code.size() < kCodeLen)
        code += kAlphabet[rng->bounded(static_cast<int>(kAlphabet.size()))];
    return code;
}

int RelayCrypto::relaySlot(const QString &code)
{
    return code.isEmpty() ? -1 : static_cast<int>(kAlphabet.indexOf(code[0])) % kRelaySlots;
}

QString RelayCrypto::normalizeCode(const QString &text)
{
    QString code;
    for (const QChar c : text.toUpper()) {
        if (c.isSpace() || c == QLatin1Char('-'))
            continue;
        if (!kAlphabet.contains(c))
            return {};
        code += c;
    }
    return code.size() == kCodeLen ? code : QString();
}

QString RelayCrypto::prettyCode(const QString &code)
{
    return code.size() == kCodeLen ? code.left(5) + QLatin1Char('-') + code.mid(5) : code;
}

QByteArray RelayCrypto::randomBytes(int n)
{
    QByteArray b(n, 0);
    for (char &c : b)
        c = static_cast<char>(QRandomGenerator::system()->bounded(256));
    return b;
}
