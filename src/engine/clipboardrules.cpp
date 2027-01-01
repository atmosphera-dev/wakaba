// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "clipboardrules.h"

#include <QSet>

#include <algorithm>

namespace wakaba::clipboard {

using namespace Qt::StringLiterals;

namespace {

const auto plainText = u"text/plain"_s;
const auto utf8Text = u"text/plain;charset=utf-8"_s;

// xwayland-satellite reads no more targets than this.
constexpr qsizetype satelliteLimit = 20;

// Qt reports some formats of other programs under another name.
QSet<QString> asQtReports(const QStringList &names)
{
    QSet<QString> result;
    for (const QString &name : names) {
        if (name == utf8Text)
            result << plainText;
        else if (name == "text/x-moz-url"_L1)
            result << u"text/uri-list"_s;
        else if (name != "DELETE"_L1)
            result << name;
    }
    return result;
}

// Compositors give text its Wayland name and drop everything that isn't a MIME
// type.
QStringList asCompositorsRename(const QStringList &targets)
{
    QStringList result;
    for (const QString &target : targets) {
        if (target == "UTF8_STRING"_L1)
            result << utf8Text;
        else if (target == "TEXT"_L1)
            result << plainText;
        else if (target.contains(u'/'))
            result << target;
    }
    return result;
}

// xwayland-satellite keeps all names but these.
QStringList asSatelliteKeeps(const QStringList &targets)
{
    QStringList result = targets.first(std::min(targets.size(), satelliteLimit));
    for (const auto name : {"TARGETS"_L1, "MULTIPLE"_L1, "SAVE_TARGETS"_L1})
        result.removeAll(name);
    return result;
}

} // namespace

const QList<Kind> &kinds()
{
    static const QList<Kind> all{
            {plainText,
             {u"UTF8_STRING"_s, utf8Text, plainText},
             {utf8Text, plainText, u"UTF8_STRING"_s}},
            {u"text/html"_s, {u"text/html"_s}, {u"text/html"_s}},
            {u"image/png"_s, {u"image/png"_s}, {u"image/png"_s}},
    };
    return all;
}

QStringList targetsFor(const QStringList &formats)
{
    QStringList result;
    for (const Kind &kind : kinds()) {
        const bool available = std::ranges::any_of(
                kind.formats, [&](const QString &format) { return formats.contains(format); });
        if (available)
            result << kind.targets;
    }
    return result;
}

const Kind *kindOfTarget(const QString &target)
{
    const auto found = std::ranges::find_if(
            kinds(), [&](const Kind &kind) { return kind.targets.contains(target); });
    return found == kinds().end() ? nullptr : &*found;
}

Step nextStep(const State &state)
{
    // Without the focus the bridge only replaces what Wakaba itself left on X11.
    // Otherwise X11 windows would go on getting that: xwayland-satellite stops
    // passing on Wayland copies after an X11 copy that it couldn't pass on.
    if (!state.focused && state.owner != Owner::Page && state.owner != Owner::Bridge)
        return Step::Nothing;
    // Emptied elsewhere: the bridge must not go on offering the old content.
    if (state.owner == Owner::Bridge)
        return state.changedSince ? Step::Offer : Step::Nothing;
    if (state.content == Content::Nothing)
        return state.owner == Owner::Page && state.changedSince ? Step::Offer : Step::Nothing;

    switch (state.owner) {
    case Owner::Nobody:
        return Step::Offer;
    case Owner::Desktop:
        return state.desktopFallsBehind ? Step::Offer : Step::AskOwner;
    case Owner::Page:
    case Owner::Program:
        return state.content == Content::FromElsewhere && state.changedSince ? Step::AskOwner
                                                                             : Step::Nothing;
    case Owner::Bridge:
        break;
    }
    return Step::Nothing;
}

bool isPassedOn(const QStringList &targets, const QStringList &formats, bool renamed)
{
    const QStringList names = renamed ? asCompositorsRename(targets) : asSatelliteKeeps(targets);
    return !names.isEmpty() && asQtReports(names) == asQtReports(formats);
}

bool offersAfterAnswer(Owner owner, const QStringList *targets, const QStringList &formats,
                       bool renamed)
{
    if (!targets)
        return true;
    // Pages can read what the desktop offers, so it keeps the clipboards equal
    // by itself. Taking the clipboard from it would only do harm.
    if (owner == Owner::Desktop)
        return false;
    // Qt's clipboard then reads from this owner. Taking the clipboard away from
    // it would leave nobody who has the content.
    return !isPassedOn(*targets, formats, renamed);
}

} // namespace wakaba::clipboard
