// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "deletefiles.h"
#include "profileregistry.h"

// All of what ProfileSessions and the backend do to a locked profile.
inline wakaba::RegistryResult removeProfile(wakaba::ProfileRegistry &registry, const QUuid &id)
{
    const auto profile = registry.profile(id);
    const auto begun = registry.beginRemoving(id, profile ? profile->handle : QString());
    if (begun != wakaba::RegistryResult::Done)
        return begun;
    wakaba::deleteWhatIsAt(registry.folderOf(id));
    return registry.finishRemoving(id);
}
