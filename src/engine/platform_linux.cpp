// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "platform.h"

#include <glib.h>

namespace wakaba::platform {

QByteArray displayBackend(const QProcessEnvironment &environment)
{
    // Not "wayland": there the engine can't reach the system clipboard, because
    // it has no window of its own that could have the focus.
    return environment.value(QStringLiteral("DISPLAY")).isEmpty() ? "headless" : "x11";
}

void prepareProcess()
{
    qputenv("MESA_SHADER_CACHE_DISABLE", "true");
    qputenv("__GL_SHADER_DISK_CACHE", "0");
    // While Qt runs the loop, the engine's own source in GLib's main context
    // always says that it must not wait. Qt would use that context too and never
    // sleep. handleEngineEvents() does what Qt then no longer does.
    qputenv("QT_NO_GLIB", "1");
}

void handleEngineEvents()
{
    // Limited, so that a flood of events can't hold up the window.
    for (int i = 0; i < 20 && g_main_context_iteration(nullptr, FALSE); ++i) { }
}

} // namespace wakaba::platform
