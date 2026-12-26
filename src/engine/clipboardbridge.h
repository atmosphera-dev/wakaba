// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>

#include <memory>

namespace wakaba {

// Lets pages and the rest of the desktop copy and paste between each other when
// the engine and Qt use different clipboards. Works as long as it exists. Each
// system has its own clipboardbridge_<name>.cpp.
class ClipboardBridge
{
public:
    // Null when both use the same clipboard, or when this one can't be reached.
    // Needs the application object.
    static std::unique_ptr<ClipboardBridge> create(const QByteArray &engineBackend);

    virtual ~ClipboardBridge() = default;
};

} // namespace wakaba
