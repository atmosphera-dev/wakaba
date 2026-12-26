// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QStringList>

// What the clipboard bridge decides, apart from how it talks to the clipboards.
// "Targets" are the names of formats on X11, "formats" those of Qt.
namespace wakaba::clipboard {

// A kind of content that is carried from one clipboard to the other.
struct Kind
{
    QString format;
    // Each list has the best name first.
    QStringList targets;
    QStringList formats;
};

// Text, HTML and PNG pictures.
const QList<Kind> &kinds();

// The targets to offer on X11 for what Qt's clipboard has.
QStringList targetsFor(const QStringList &formats);

// The kind that a target asks for, or null.
const Kind *kindOfTarget(const QString &target);

enum class Owner {
    Nobody,
    Bridge,
    Page,
    // The program that passes clipboards on between X11 and Wayland: the
    // compositor, or xwayland-satellite.
    Desktop,
    Program,
};

enum class Content {
    Nothing,
    FromPage,
    FromElsewhere,
};

struct State
{
    bool focused = false;
    Owner owner = Owner::Nobody;
    Content content = Content::Nothing;
    // Qt's clipboard changed after the X11 clipboard got its owner.
    bool changedSince = false;
    // The desktop only follows the other clipboard while an X11 window has the
    // focus, so what it offers may be old.
    bool desktopFallsBehind = false;
};

enum class Step {
    Nothing,
    // Ask the owner of the X11 clipboard for its targets, then decide.
    AskOwner,
    // Offer what Qt's clipboard has on X11.
    Offer,
};

Step nextStep(const State &state);

// Whether these formats are what the desktop makes of these targets when it
// passes an X11 clipboard on.
bool isPassedOn(const QStringList &targets, const QStringList &formats, bool renamed);

// The step after AskOwner. The targets are null when the owner refused.
bool offersAfterAnswer(Owner owner, const QStringList *targets, const QStringList &formats,
                       bool renamed);

} // namespace wakaba::clipboard
