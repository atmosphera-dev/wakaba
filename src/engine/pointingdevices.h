// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>

namespace wakaba {

// What the kid points with. Pages ask for it, for example to open a menu on pointing. The
// engine would look for devices itself, but it has no window and sees none.
struct PointingDevices
{
    // Something that hits a small spot and can rest there without a click.
    bool mouse = false;
    // Fingers on the screen.
    bool touch = false;

    bool operator==(const PointingDevices &) const = default;

    // Those that Qt knows. Needs the application object. Where it knows none, it is a mouse:
    // this is a program for the desktop.
    static PointingDevices present();
};

// The same as a setting of the engine, which answers like Chromium with these devices.
QByteArray engineSettingOf(const PointingDevices &devices);

} // namespace wakaba
