// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QObject>
#include <QPointF>
#include <QString>
#include <QUrl>
#include <QtQmlIntegration/qqmlintegration.h>

#include <functional>

namespace wakaba {

// What is at the place in a page where the kid asked for a menu, and what can be done
// with it. The menu itself is up to the window.
class PageTarget : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Belongs to a page view")
    // From asked() until close(), or until the page doesn't need a menu any more.
    Q_PROPERTY(bool active READ isActive NOTIFY changed)
    // In the coordinates of the page view.
    Q_PROPERTY(QPointF position READ position NOTIFY changed)
    // Only links to other web pages count.
    Q_PROPERTY(QUrl link READ link NOTIFY changed)
    Q_PROPERTY(bool hasLink READ hasLink NOTIFY changed)
    // Whether a click on it would lead there.
    Q_PROPERTY(bool canFollow READ canFollow NOTIFY changed)
    Q_PROPERTY(bool hasPicture READ hasPicture NOTIFY changed)
    Q_PROPERTY(bool canCopy READ canCopy NOTIFY changed)
    Q_PROPERTY(bool takesText READ takesText NOTIFY changed)
    Q_PROPERTY(bool canPaste READ canPaste NOTIFY changed)

public:
    struct Place
    {
        QPointF position = {};
        QUrl link = {};
        bool canFollow = false;
        bool hasPicture = false;
        bool canCopy = false;
        bool takesText = false;
        bool canPaste = false;
    };

    // How the engine does it.
    struct Actions
    {
        std::function<void()> copy;
        std::function<void()> paste;
        // Gives the picture as PNG, or nothing when it can't be read.
        std::function<void(std::function<void(const QByteArray &)>)> readPicture;
        // The menu is gone.
        std::function<void()> ended;
    };

    explicit PageTarget(QObject *parent = nullptr);
    ~PageTarget() override;

    bool isActive() const { return m_active; }
    QPointF position() const { return m_place.position; }
    QUrl link() const { return m_place.link; }
    bool hasLink() const { return !m_place.link.isEmpty(); }
    bool canFollow() const { return hasLink() && m_place.canFollow; }
    bool hasPicture() const { return m_place.hasPicture; }
    bool canCopy() const { return m_place.canCopy; }
    bool takesText() const { return m_place.takesText; }
    bool canPaste() const { return m_place.canPaste; }

    // These work until the next asked(), also after close().
    Q_INVOKABLE void copy();
    Q_INVOKABLE void paste();
    Q_INVOKABLE void copyLink();
    Q_INVOKABLE void copyPicture();
    Q_INVOKABLE void close();

    void ask(Place place, Actions actions);
    // The page is gone, and everything in it.
    void forget();

signals:
    void changed();
    void asked();

private:
    Place m_place;
    Actions m_actions;
    bool m_active = false;
};

// The address of a link, if it leads to a web page.
QUrl webLink(const QString &address);

} // namespace wakaba
