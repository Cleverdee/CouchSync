// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "MpvItem.h"

#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

// Recently watched files (with a still and how far you got) and the previous/next file in the
// current folder, so a season plays through without a playlist.
class Library : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(MpvItem *player READ player WRITE setPlayer NOTIFY playerChanged)
    // [{path, title, position, duration, still}], newest first, existing files only.
    Q_PROPERTY(QVariantList recent READ recent NOTIFY recentChanged)
    Q_PROPERTY(QString previousFile READ previousFile NOTIFY neighboursChanged)
    Q_PROPERTY(QString nextFile READ nextFile NOTIFY neighboursChanged)

public:
    static constexpr int kMaxRecent = 12;

    explicit Library(QObject *parent = nullptr);

    MpvItem *player() const { return m_player; }
    void setPlayer(MpvItem *player);
    QVariantList recent() const { return m_recent; }
    QString previousFile() const { return m_previous; }
    QString nextFile() const { return m_next; }

    Q_INVOKABLE void remember();  // saves the current position now
    Q_INVOKABLE void finish();    // about to stop or switch files: position and a last still
    Q_INVOKABLE void forget(const QString &path);
    // "Some.Movie.2019.1080p.mkv" -> "Some Movie 2019 1080p"
    Q_INVOKABLE static QString titleOf(const QString &path);

signals:
    void playerChanged();
    void recentChanged();
    void neighboursChanged();

private:
    void load();
    void save();
    void onFileLoaded();
    void captureStill();
    void findNeighbours();

    MpvItem *m_player = nullptr;
    QVariantList m_recent;
    QString m_current;
    QString m_previous;
    QString m_next;
    QTimer m_autosave;
    QTimer m_stillTimer;
};
