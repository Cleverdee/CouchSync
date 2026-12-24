// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QVersionNumber>

// "v1.2.3" or "1.2.3"; null for anything else (test tags, "v1.2.3-rc1").
inline QVersionNumber releaseVersion(const QString &tag)
{
    qsizetype end = 0;
    const QString s = tag.startsWith(QLatin1Char('v')) ? tag.mid(1) : tag;
    const QVersionNumber v = QVersionNumber::fromString(s, &end);
    return end == s.size() && v.segmentCount() == 3 ? v : QVersionNumber();
}

// The newest downloadable release in GitHub's release list. Pre-releases count, because every 0.x is one.
inline QVersionNumber newestRelease(const QByteArray &json)
{
    QVersionNumber best;
    const QJsonArray releases = QJsonDocument::fromJson(json).array();
    for (const QJsonValue &r : releases) {
        const QVersionNumber v = releaseVersion(r["tag_name"].toString());
        if (r["draft"].toBool() || v.isNull() || v <= best)
            continue;
        const QJsonArray assets = r["assets"].toArray(); // empty while the release is still being uploaded
        for (const QJsonValue &a : assets)
            if (a["name"].toString().endsWith(QLatin1String("-win64.zip")))
                best = v;
    }
    return best;
}
