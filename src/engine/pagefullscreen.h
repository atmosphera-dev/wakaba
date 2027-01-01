// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QString>
#include <QtQmlIntegration/qqmlintegration.h>

#include <functional>

namespace wakaba {

// Whether a page may fill the screen, as videos do. Only Wakaba decides that: the page gets it
// once for each click or key in it, and loses it whenever Wakaba says so, whatever the page does.
class PageFullScreen : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Belongs to a page view")
    Q_PROPERTY(bool active READ isActive NOTIFY changed)
    // Whose page it is. From its address, and not from anything that the page says.
    Q_PROPERTY(QString site READ site NOTIFY changed)

public:
    // How the engine does it.
    struct Actions
    {
        // Whether the kid sees the page, and is asked nothing.
        std::function<bool()> isPossible;
        std::function<QString()> site;
        // Tells the page that it is over.
        std::function<void()> leave;
    };

    explicit PageFullScreen(Actions actions, QObject *parent = nullptr);

    bool isActive() const { return m_active; }
    QString site() const { return m_site; }

    Q_INVOKABLE void leave();

    // The kid clicked in the page or pressed a key there.
    void noteUse() { m_wasUsed = true; }
    // The page fills its view now, or doesn't any more.
    void pageChanged(bool full);

signals:
    void changed();
    // Each time, also for the same site. The kid has to be told.
    void entered();

private:
    void end();

    const Actions m_actions;
    QString m_site;
    bool m_active = false;
    bool m_wasUsed = false;
};

} // namespace wakaba
