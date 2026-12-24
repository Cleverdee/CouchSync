// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

// Asks GitHub whether there is a newer release. It never downloads or installs anything itself.
class UpdateChecker : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(State state READ state NOTIFY changed)
    Q_PROPERTY(QString version READ version NOTIFY changed) // the newer release, when state is Available
    Q_PROPERTY(bool offer READ offer NOTIFY changed)        // show it on the home screen (not dismissed)
    Q_PROPERTY(bool automatic READ automatic WRITE setAutomatic NOTIFY automaticChanged)

public:
    enum State { Idle, Checking, UpToDate, Available, Failed };
    Q_ENUM(State)

    explicit UpdateChecker(QObject *parent = nullptr) : QObject(parent) {}

    State state() const { return m_state; }
    QString version() const { return m_version; }
    bool offer() const;
    bool automatic() const;
    void setAutomatic(bool on);

    Q_INVOKABLE void check();
    Q_INVOKABLE void openDownloadPage() const;
    Q_INVOKABLE void dismiss(); // don't offer this version again

signals:
    void changed();
    void automaticChanged();

private:
    void set(State state, const QString &version = {});

    QNetworkAccessManager m_net;
    State m_state = Idle;
    QString m_version;
};
