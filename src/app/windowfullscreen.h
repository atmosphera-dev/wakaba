// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QPointer>
#include <QWindow>
#include <QtQmlIntegration/qqmlintegration.h>

namespace wakaba {

// A window that fills the screen: with all its bars when the kid wants that, or because its
// page does. When the page is done, the window is as it was before.
class WindowFullScreen : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QWindow *target READ target WRITE setTarget NOTIFY targetChanged REQUIRED)
    // Whether the page fills it. Who sets this also listens to pageEndWanted().
    Q_PROPERTY(bool byPage READ isByPage WRITE setByPage NOTIFY byPageChanged)

public:
    explicit WindowFullScreen(QObject *parent = nullptr);

    QWindow *target() const { return m_window; }
    void setTarget(QWindow *window);
    bool isByPage() const { return m_byPage; }
    void setByPage(bool byPage);

    // What F11 does.
    Q_INVOKABLE void toggle();

signals:
    void targetChanged();
    void byPageChanged();
    // The kid wants the window back, here or with a key of the desktop.
    void pageEndWanted();

private:
    bool isFull() const;
    void setFull(bool full);

    QPointer<QWindow> m_window;
    bool m_byPage = false;
    // Whether it filled the screen before the page did.
    bool m_wasFull = false;
};

} // namespace wakaba
