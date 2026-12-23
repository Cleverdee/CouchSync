// SPDX-License-Identifier: GPL-3.0-or-later
#include "WindowFrame.h"

#include <QCoreApplication>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <dwmapi.h>
#include <windowsx.h>

namespace {

// Not in older SDK headers.
constexpr DWORD kCornerPreference = 33;  // DWMWA_WINDOW_CORNER_PREFERENCE
constexpr DWORD kBorderColor = 34;       // DWMWA_BORDER_COLOR
constexpr DWORD kDarkMode = 20;          // DWMWA_USE_IMMERSIVE_DARK_MODE

int frameThickness(HWND hwnd)
{
    const UINT dpi = GetDpiForWindow(hwnd);
    return GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
}

bool contains(const QQuickItem *item, const QPointF &scenePos)
{
    return item && item->isVisible() && item->contains(item->mapFromScene(scenePos));
}

}  // namespace
#endif

WindowFrame::~WindowFrame()
{
    if (m_active)
        QCoreApplication::instance()->removeNativeEventFilter(this);
}

void WindowFrame::setBorderColor(const QColor &c)
{
    if (m_border == c)
        return;
    m_border = c;
    applyLook();
    emit borderColorChanged();
}

void WindowFrame::setSquare(bool square)
{
    if (m_square == square)
        return;
    m_square = square;
    applyLook();
    emit squareChanged();
}

void WindowFrame::setMaxState(bool hover, bool down)
{
    if (m_maxHover == hover && m_maxDown == down)
        return;
    m_maxHover = hover;
    m_maxDown = down;
    emit maximizeStateChanged();
}

#ifndef Q_OS_WIN

void WindowFrame::install() {}
void WindowFrame::applyLook() {}
bool WindowFrame::nativeEventFilter(const QByteArray &, void *, qintptr *) { return false; }

#else

void WindowFrame::install()
{
    if (m_active || !m_window || !m_titleBar)
        return;
    const auto hwnd = reinterpret_cast<HWND>(m_window->winId());
    m_active = true;
    QCoreApplication::instance()->installNativeEventFilter(this);
    applyLook();
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    emit activeChanged();
}

void WindowFrame::applyLook()
{
    if (!m_active)
        return;
    // Windows 11 only; older versions ignore these.
    const auto hwnd = reinterpret_cast<HWND>(m_window->winId());
    const COLORREF color = RGB(m_border.red(), m_border.green(), m_border.blue());
    DwmSetWindowAttribute(hwnd, kBorderColor, &color, sizeof color);
    const int corners = m_square ? 1 : 0;  // DWMWCP_DONOTROUND : DWMWCP_DEFAULT
    DwmSetWindowAttribute(hwnd, kCornerPreference, &corners, sizeof corners);
    const BOOL dark = m_border.lightnessF() < 0.5f;
    DwmSetWindowAttribute(hwnd, kDarkMode, &dark, sizeof dark);
}

bool WindowFrame::nativeEventFilter(const QByteArray &, void *message, qintptr *result)
{
    // Posted messages (mouse clicks) come straight from the dispatcher, which passes no `result`.
    qintptr unused = 0;
    if (!result)
        result = &unused;
    const MSG *msg = static_cast<MSG *>(message);
    if (!msg->hwnd || !m_window->handle() || msg->hwnd != reinterpret_cast<HWND>(m_window->winId()))
        return false;
    const HWND hwnd = msg->hwnd;
    if (!(GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_CAPTION))
        return false;  // full screen: no frame at all

    switch (msg->message) {
    case WM_NCCALCSIZE: {
        if (!msg->wParam)
            return false;
        RECT &rect = reinterpret_cast<NCCALCSIZE_PARAMS *>(msg->lParam)->rgrc[0];
        const LONG top = rect.top;
        DefWindowProcW(hwnd, WM_NCCALCSIZE, msg->wParam, msg->lParam);
        // A maximized window hangs over the screen edge by its frame.
        rect.top = top + (IsZoomed(hwnd) ? frameThickness(hwnd) : 0);
        *result = 0;
        return true;
    }
    case WM_NCHITTEST: {
        const LRESULT native = DefWindowProcW(hwnd, WM_NCHITTEST, msg->wParam, msg->lParam);
        if (native != HTCLIENT && native != HTCAPTION && native != HTTOP)
            return false;  // left, right and bottom borders
        POINT p{GET_X_LPARAM(msg->lParam), GET_Y_LPARAM(msg->lParam)};
        ScreenToClient(hwnd, &p);
        const QPointF pos = QPointF(p.x, p.y) / m_window->devicePixelRatio();
        *result = HTCLIENT;
        if (contains(m_maxButton, pos)) {
            *result = HTMAXBUTTON;
        } else if (!IsZoomed(hwnd) && p.y < frameThickness(hwnd) / 2) {
            *result = HTTOP;
        } else if (contains(m_titleBar, pos)) {
            const bool onControl = std::any_of(m_controls.cbegin(), m_controls.cend(),
                                               [&](const QQuickItem *c) { return contains(c, pos); });
            if (!onControl)
                *result = HTCAPTION;
        }
        return true;
    }
    case WM_NCMOUSEMOVE: {
        const bool over = msg->wParam == HTMAXBUTTON;
        if (over && !m_maxHover) {
            TRACKMOUSEEVENT track{sizeof track, TME_LEAVE | TME_NONCLIENT, hwnd, 0};
            TrackMouseEvent(&track);
        }
        setMaxState(over, over && m_maxDown);
        return false;
    }
    case WM_NCMOUSELEAVE:
    case WM_MOUSEMOVE:
        setMaxState(false, false);
        return false;
    case WM_NCLBUTTONDOWN:
    case WM_NCLBUTTONDBLCLK:
        if (msg->wParam != HTMAXBUTTON)
            return false;
        setMaxState(true, true);
        *result = 0;
        return true;
    case WM_NCLBUTTONUP:
        if (msg->wParam != HTMAXBUTTON)
            return false;
        if (m_maxDown)
            emit maximizeClicked();
        setMaxState(false, false);
        *result = 0;
        return true;
    default:
        return false;
    }
}

#endif
