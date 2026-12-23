// SPDX-License-Identifier: GPL-3.0-or-later
#include "Library.h"

#include "MpvItem.h"

#include <QCollator>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>

namespace {

const QStringList kVideoGlobs{"*.mkv", "*.mp4", "*.m4v", "*.avi", "*.webm", "*.mov", "*.wmv", "*.flv",
                              "*.ts",  "*.m2ts", "*.mpg", "*.mpeg", "*.ogv"};

QString stillPath(const QString &file)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/stills");
    QDir().mkpath(dir);
    const QByteArray id = QCryptographicHash::hash(file.toUtf8(), QCryptographicHash::Sha1).toHex().left(20);
    return dir + QLatin1Char('/') + QString::fromLatin1(id) + QStringLiteral(".jpg");
}

}  // namespace

Library::Library(QObject *parent) : QObject(parent)
{
    load();
    m_autosave.setInterval(15'000);
    connect(&m_autosave, &QTimer::timeout, this, &Library::remember);
    m_stillTimer.setSingleShot(true);
    m_stillTimer.setInterval(20'000);
    connect(&m_stillTimer, &QTimer::timeout, this, &Library::captureStill);
}

void Library::setPlayer(MpvItem *player)
{
    if (m_player == player)
        return;
    if (m_player)
        m_player->disconnect(this);
    m_player = player;
    if (m_player) {
        connect(m_player, &MpvItem::fileLoadedChanged, this, &Library::onFileLoaded);
        connect(m_player, &MpvItem::stillSaved, this, [this] {
            load();
            emit recentChanged();
        });
        connect(m_player, &MpvItem::pausedChanged, this, [this] {
            if (m_player->paused() && m_player->fileLoaded()) {
                remember();
                captureStill();
            }
        });
    }
    emit playerChanged();
}

void Library::load()
{
    const QJsonArray arr = QJsonDocument::fromJson(QSettings().value(QStringLiteral("library/recent")).toByteArray()).array();
    m_recent.clear();
    for (const QJsonValue &v : arr) {
        QVariantMap e = v.toObject().toVariantMap();
        const QString path = e.value("path").toString();
        if (!QFileInfo::exists(path))
            continue;
        const QString still = stillPath(path);
        // The fragment changes with the picture, so the view knows to load it again.
        const QFileInfo info(still);
        QUrl url = QUrl::fromLocalFile(still);
        url.setFragment(QString::number(info.lastModified().toMSecsSinceEpoch()));
        e["still"] = info.exists() ? url.toString() : QString();
        m_recent.append(e);
    }
}

void Library::save()
{
    QSettings().setValue(QStringLiteral("library/recent"),
                         QJsonDocument(QJsonArray::fromVariantList(m_recent)).toJson(QJsonDocument::Compact));
}

void Library::onFileLoaded()
{
    if (!m_player->fileLoaded()) {
        m_autosave.stop();
        m_stillTimer.stop();
        load();  // the home screen is about to show: pick up new stills
        emit recentChanged();
        return;
    }
    m_current = m_player->path();
    findNeighbours();
    m_autosave.start();
    m_stillTimer.start();
    remember();
}

void Library::remember()
{
    if (!m_player || !m_player->fileLoaded() || !QFileInfo(m_current).isFile())
        return;
    QVariantMap e;
    for (qsizetype i = 0; i < m_recent.size(); ++i) {
        if (m_recent[i].toMap().value("path").toString() == m_current) {
            e = m_recent.takeAt(i).toMap();
            break;
        }
    }
    e["path"] = m_current;
    e["title"] = titleOf(m_current);
    // Right after loading, the resume position isn't known yet: don't overwrite it with 0.
    if (m_player->position() > 1 || !e.contains("position"))
        e["position"] = m_player->position();
    if (m_player->duration() > 0)
        e["duration"] = m_player->duration();
    m_recent.prepend(e);
    while (m_recent.size() > kMaxRecent)
        QFile::remove(stillPath(m_recent.takeLast().toMap().value("path").toString()));
    save();
    emit recentChanged();
}

void Library::finish()
{
    remember();
    captureStill();
}

void Library::forget(const QString &path)
{
    m_recent.removeIf([&](const QVariant &v) { return v.toMap().value("path").toString() == path; });
    QFile::remove(stillPath(path));
    save();
    emit recentChanged();
}

void Library::captureStill()
{
    if (m_player && m_player->fileLoaded() && QFileInfo(m_current).isFile())
        m_player->saveStill(stillPath(m_current));
}

void Library::findNeighbours()
{
    m_previous.clear();
    m_next.clear();
    const QFileInfo info(m_current);
    if (info.isFile()) {
        QStringList files = info.dir().entryList(kVideoGlobs, QDir::Files);
        QCollator collator;
        collator.setNumericMode(true);  // episode 2 before episode 10
        collator.setCaseSensitivity(Qt::CaseInsensitive);
        std::sort(files.begin(), files.end(), collator);
        const qsizetype i = files.indexOf(info.fileName());
        if (i > 0)
            m_previous = info.dir().filePath(files[i - 1]);
        if (i >= 0 && i + 1 < files.size())
            m_next = info.dir().filePath(files[i + 1]);
    }
    emit neighboursChanged();
}

QString Library::titleOf(const QString &path)
{
    QString t = QFileInfo(path).completeBaseName();
    if (!t.contains(QLatin1Char(' ')))
        t.replace(QLatin1Char('.'), QLatin1Char(' ')).replace(QLatin1Char('_'), QLatin1Char(' '));
    return t;
}
