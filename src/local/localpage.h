// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>
#include <QUrl>

namespace wakaba {

// The pages Wakaba shows itself when there is no page of a site to show.
enum class LocalPage {
    // What was typed can't be an address.
    NotAnAddress,
    // No computer has that name.
    NoSuchPlace,
    // The computer does not answer.
    NoAnswer,
    // What the site has stored in the profile can't be read.
    Damaged,
    // The certificate is not good. There is no way around it.
    NotSafe,
    // The profile's own lists don't let it open.
    Blocked,
    // The page's process is gone.
    Stopped,
};

// Another place of the bar, where the kid can open a site instead.
struct LocalPagePlace
{
    QString name = {};
    // The picture itself, as a "data:" address.
    QUrl picture = {};
    bool locked = false;
    QUrl link = {};
};

// What varies in these pages. A page ignores what it doesn't use.
struct LocalPageDetails
{
    // The address that was asked for. The page names its host, and Reload goes there.
    QUrl address = {};
    // For Blocked: why, in a sentence for the kid. The profile is in it as %1.
    QString reason = {};
    QString profile = {};
    // For Blocked: where "Go back" leads. Without it there is nothing to go back to.
    QUrl back = {};
    // For Blocked: where else it can be opened.
    QList<LocalPagePlace> places = {};
};

// The whole page as HTML. It has no script and asks for nothing from outside.
QString localPage(LocalPage page, const LocalPageDetails &details = {});

// The title for the tab, the same as in the page.
QString localPageTitle(LocalPage page, const LocalPageDetails &details = {});

// The page that a new tab of a profile begins with, as long as nobody has saved another one.
QString startPage(const QString &handle);

// A font that those pages use, by the name of its file. Empty when there is no such font.
QByteArray localFont(const QString &name);

// Replaces every {{name}} by its value. The values are not looked through again, so
// a value can't bring in another one. A name without a value becomes nothing.
QString filledTemplate(const QString &text, const QHash<QString, QString> &values);

// The address as a link target: only http and https, otherwise empty.
QString linkTarget(const QUrl &address);

} // namespace wakaba
