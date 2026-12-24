// SPDX-License-Identifier: GPL-3.0-or-later
#include "UpdateChecker.h"

#include "Releases.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QNetworkReply>
#include <QSettings>
#include <QUrl>

namespace {
const QString kAutomatic = QStringLiteral("update/automatic");
const QString kDismissed = QStringLiteral("update/dismissed");
}  // namespace

bool UpdateChecker::offer() const
{
    return m_state == Available && QSettings().value(kDismissed).toString() != m_version;
}

bool UpdateChecker::automatic() const { return QSettings().value(kAutomatic, true).toBool(); }

void UpdateChecker::setAutomatic(bool on)
{
    if (on == automatic())
        return;
    QSettings().setValue(kAutomatic, on);
    emit automaticChanged();
}

void UpdateChecker::set(State state, const QString &version)
{
    m_state = state;
    m_version = version;
    emit changed();
}

void UpdateChecker::check()
{
    if (m_state == Checking)
        return;
    set(Checking);

    QNetworkRequest request(QUrl(QStringLiteral("https://api.github.com/repos/Cleverdee/CouchSync/releases?per_page=10")));
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("CouchSync")); // GitHub requires one
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setTransferTimeout(10'000);
    QNetworkReply *reply = m_net.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        const QVersionNumber newest = reply->error() == QNetworkReply::NoError ? newestRelease(reply->readAll())
                                                                              : QVersionNumber();
        if (newest.isNull())
            set(Failed);
        else if (newest > releaseVersion(QCoreApplication::applicationVersion()))
            set(Available, newest.toString());
        else
            set(UpToDate);
    });
}

void UpdateChecker::openDownloadPage() const
{
    if (m_state == Available)
        QDesktopServices::openUrl(QUrl(QStringLiteral("https://github.com/Cleverdee/CouchSync/releases/tag/v") + m_version));
}

void UpdateChecker::dismiss()
{
    QSettings().setValue(kDismissed, m_version);
    emit changed();
}
