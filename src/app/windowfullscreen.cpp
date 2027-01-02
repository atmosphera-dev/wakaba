// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "windowfullscreen.h"

namespace wakaba {

WindowFullScreen::WindowFullScreen(QObject *parent) : QObject(parent) { }

void WindowFullScreen::setTarget(QWindow *window)
{
    if (m_window == window)
        return;
    if (m_window)
        m_window->disconnect(this);
    m_window = window;
    if (window) {
        connect(window, &QWindow::visibilityChanged, this, [this] {
            if (m_byPage && !isFull())
                emit pageEndWanted();
        });
    }
    emit targetChanged();
}

void WindowFullScreen::setByPage(bool byPage)
{
    if (m_byPage == byPage)
        return;
    if (byPage)
        m_wasFull = isFull();
    // Before the window changes, which is a sign of its own.
    m_byPage = byPage;
    if (!m_wasFull)
        setFull(byPage);
    emit byPageChanged();
}

void WindowFullScreen::toggle()
{
    if (m_byPage)
        emit pageEndWanted();
    else
        setFull(!isFull());
}

bool WindowFullScreen::isFull() const
{
    return m_window && m_window->windowStates().testFlag(Qt::WindowFullScreen);
}

void WindowFullScreen::setFull(bool full)
{
    // It stays maximized behind that.
    if (m_window)
        m_window->setWindowStates(m_window->windowStates().setFlag(Qt::WindowFullScreen, full));
}

} // namespace wakaba
