// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

namespace wakaba {

class OpenPages;

// Where a page's cookies, storage and network state live, which is what makes a
// browsing mode. Every page view needs one; there is no default.
class BrowsingContext : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("The engine creates contexts")
    // The native context exists. Settings can be read before it can browse.
    Q_PROPERTY(bool ready READ isReady NOTIFY readyChanged)
    Q_PROPERTY(bool browsingReady READ isBrowsingReady NOTIFY browsingReadyChanged)
    // Ads and trackers are not blocked, because the lists for that are missing or damaged.
    Q_PROPERTY(bool unprotected READ isUnprotected NOTIFY unprotectedChanged)

public:
    struct Native;

    // open() makes the context itself, once Alloy is initialized.
    explicit BrowsingContext(OpenPages *pages, QObject *parent);
    ~BrowsingContext() override;

    // For a context that exists already, which open() is not needed for.
    BrowsingContext(std::unique_ptr<Native> native, QObject *parent);

    void open();
    // A page is wanted. Starts private native initialization if lists still load.
    void prepareToBrowse();
    // Lets go of the context, so no more pages can be opened in it.
    void close();

    // The context ends with its user, usually the window it was made for: this object is
    // deleted then. What Alloy keeps for it, like cookies, cache and connections, goes with
    // the last of its pages. That can be later, while one is kept for a download.
    void endWith(QObject *user);

    // To be called when the kid uses something that belongs to these pages, but isn't
    // one. A profile locks when it isn't used.
    Q_INVOKABLE void noteActivity();

    bool isReady() const;
    bool isBrowsingReady() const;
    bool isUnprotected() const;
    const Native &native() const;

signals:
    void readyChanged();
    void browsingReadyChanged();
    void unprotectedChanged();

private:
    void watchLists();
    void listsChanged();

    std::unique_ptr<Native> d;
};

} // namespace wakaba
