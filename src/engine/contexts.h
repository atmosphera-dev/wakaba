// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "siterules.h"

#include <QByteArray>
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
    // Pages can only be opened once the context is ready.
    Q_PROPERTY(bool ready READ isReady NOTIFY readyChanged)
    // Ads and trackers are not blocked, because the lists for that are missing or damaged.
    Q_PROPERTY(bool unprotected READ isUnprotected NOTIFY unprotectedChanged)
    // Whether a new tab begins with a page here; see StartPage.
    Q_PROPERTY(bool startPage READ hasStartPage NOTIFY startPageChanged)

public:
    struct Native;
    enum class Mode { NoProfile, Guest };

    // open() makes the context itself, once Alloy is initialized.
    explicit BrowsingContext(OpenPages *pages, QObject *parent, Mode mode = Mode::NoProfile);
    ~BrowsingContext() override;

    // For a context that exists already, which open() is not needed for.
    BrowsingContext(std::unique_ptr<Native> native, QObject *parent);

    void open();
    // Lets go of the context, so no more pages can be opened in it.
    void close();

    // The context ends with its user, usually the window it was made for: this object is
    // deleted then. What Alloy keeps for it, like cookies, cache and connections, goes with
    // the last of its pages. That can be later, while one is kept for a download.
    void endWith(QObject *user);

    // To be called when the kid uses something that belongs to these pages, but isn't
    // one. A profile locks when it isn't used.
    Q_INVOKABLE void noteActivity();
    // A page is there, or went on. It may have stored something that is worth saving.
    void notePageChange();

    // Which sites open here, from now on and in the pages that are open already.
    void setSites(const SiteLists &sites);

    // The page that a new tab begins with: as it comes, and what was saved instead of it.
    void setUsualStartPage(const QByteArray &html, const QByteArray &picture);
    void setSavedStartPage(const QByteArray &html);
    bool hasStartPage() const;

    bool isReady() const;
    bool isUnprotected() const;
    const Native &native() const;

signals:
    void readyChanged();
    void unprotectedChanged();
    void sitesChanged();
    // It is there now, or it is another one.
    void startPageChanged();

private:
    void watchLists();

    const Mode m_mode = Mode::NoProfile;
    std::unique_ptr<Native> d;
};

} // namespace wakaba
