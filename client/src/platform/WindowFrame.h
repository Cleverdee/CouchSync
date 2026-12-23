// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QAbstractNativeEventFilter>
#include <QColor>
#include <QObject>
#include <QQmlListProperty>
#include <QQuickItem>
#include <QQuickWindow>
#include <QtQml/qqmlregistration.h>

// Lets QML draw the title bar while the window stays a real Windows window: dragging, edge
// resizing, Aero Snap, the Windows 11 snap-layout flyout, shadow and system menu all keep working.
// Only the caption strip is removed; the invisible resize borders remain native.
// On other platforms `active` stays false and the native title bar is used.
class WindowFrame : public QObject, public QAbstractNativeEventFilter
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QQuickWindow *window MEMBER m_window)
    Q_PROPERTY(QQuickItem *titleBar MEMBER m_titleBar)
    Q_PROPERTY(QQuickItem *maximizeButton MEMBER m_maxButton)
    Q_PROPERTY(QQmlListProperty<QQuickItem> controls READ controls CONSTANT) // clickable parts of titleBar
    Q_PROPERTY(QColor borderColor READ borderColor WRITE setBorderColor NOTIFY borderColorChanged)
    Q_PROPERTY(bool square READ square WRITE setSquare NOTIFY squareChanged)
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    // Windows owns the mouse over the maximize button (that's how the snap flyout works).
    Q_PROPERTY(bool maximizeHovered READ maximizeHovered NOTIFY maximizeStateChanged)
    Q_PROPERTY(bool maximizePressed READ maximizePressed NOTIFY maximizeStateChanged)

public:
    explicit WindowFrame(QObject *parent = nullptr) : QObject(parent) {}
    ~WindowFrame() override;

    QQmlListProperty<QQuickItem> controls() { return {this, &m_controls}; }
    QColor borderColor() const { return m_border; }
    void setBorderColor(const QColor &c);
    bool square() const { return m_square; }
    void setSquare(bool square);
    bool active() const { return m_active; }
    bool maximizeHovered() const { return m_maxHover; }
    bool maximizePressed() const { return m_maxDown; }

    Q_INVOKABLE void install();

    bool nativeEventFilter(const QByteArray &type, void *message, qintptr *result) override;

signals:
    void borderColorChanged();
    void squareChanged();
    void activeChanged();
    void maximizeStateChanged();
    void maximizeClicked();

private:
    void applyLook();
    void setMaxState(bool hover, bool down);

    QQuickWindow *m_window = nullptr;
    QQuickItem *m_titleBar = nullptr;
    QQuickItem *m_maxButton = nullptr;
    QList<QQuickItem *> m_controls;
    QColor m_border;
    bool m_square = false;
    bool m_active = false;
    bool m_maxHover = false;
    bool m_maxDown = false;
};
