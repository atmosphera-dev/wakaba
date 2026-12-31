// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>
#include <QStringList>
#include <QStringView>
#include <QUrl>

#include <optional>

namespace wakaba {

// A site in these lists is a domain, and means its subdomains too. It is kept the way the
// engine compares names: in small letters, umlauts as "xn--", without a dot at the end. An IP
// address only means itself.

// The site that somebody typed or pasted, also as a whole address. Nothing if there is none.
std::optional<QString> siteFromText(QStringView text);

// Whether such a site belongs to somebody. A single word like "google" would never fit, and one
// like "com" or "github.io" is only what the names of many end with. What is in a list already
// counts as it is.
bool isWholeSite(const QString &site);

// The way people read it.
QString siteToShow(const QString &site);

// Which sites one profile may open.
struct SiteLists
{
    QStringList blocked = {};
    QStringList allowed = {};
    // What was stored and can't be understood, for example from a later Wakaba. It is kept as it
    // is, and nothing opens meanwhile.
    QString unreadable = {};

    bool areReadable() const { return unreadable.isEmpty(); }
    bool areEmpty() const { return blocked.isEmpty() && allowed.isEmpty() && areReadable(); }

    // A site is only in one of them, so this takes it out of the other.
    void block(const QString &site);
    void allow(const QString &site);
    void remove(const QString &site);

    bool operator==(const SiteLists &) const = default;
};

QString siteListsToText(const SiteLists &lists);
SiteLists siteListsFromText(const QString &text);

enum class SiteAnswer {
    Opens,
    // It is on the list of blocked sites.
    Blocked,
    // There is a list of allowed sites, and it isn't on that.
    NotAllowed,
    // Nobody knows, because the lists can't be read.
    Unknown,
};

// Whether a page may be shown. Where both lists name a site, the longer name counts.
SiteAnswer answerForPage(const SiteLists &lists, const QUrl &address);

// Whether something that a page asks for may be loaded. Only the blocked sites count: an
// allowed page needs what it has elsewhere.
SiteAnswer answerForPart(const SiteLists &lists, const QUrl &address);

// Two ways to tell the engine what the last function says, for what it doesn't ask about. Both
// are weaker. The engine takes the first as whole domains or single names, without exceptions:
// what has an allowed site below it is not in there.
QStringList sitesWithoutExceptions(const SiteLists &lists);
// And as filters for WebSockets, in the language of ad blockers. These know subdomains and
// exceptions, but a site can only be blocked below one that is allowed, and not the other way
// round once more.
QString socketFilters(const SiteLists &lists);

} // namespace wakaba
