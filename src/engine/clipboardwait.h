// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <memory>
#include <vector>

namespace wakaba {

// Lets the engine answer when Qt waits for it. Where both use the same clipboard, Qt asks
// the engine for what a page copied, and stops everything else on this thread until the
// answer is there. But the engine lives on this thread too. Works as long as it exists.
// Each system has its own clipboardwait_<name>.cpp.
class ClipboardWait
{
public:
    // The sources are those of platform::engineEventSources(). Null where Qt never waits
    // like that. Needs the application object.
    static std::unique_ptr<ClipboardWait> create(const std::vector<int> &engineSources);

    // To be called before the sources are closed.
    virtual ~ClipboardWait() = default;
};

} // namespace wakaba
