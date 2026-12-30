// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "entrycontexts.h"

#include "alloyprofilebackend.h"
#include "engine.h"
#include "profilesessions.h"

namespace wakaba {

EntryContexts entryContexts(Engine &engine, const ProfileSessions &sessions)
{
    return {[&engine] { return engine.createNoProfileContext(); },
            [&engine] { return engine.createGuestContext(); },
            [&engine, &sessions](const QUuid &profile) -> BrowsingContext * {
                // The backend has it a little earlier and can keep it a little longer.
                const ProfileSession *session = sessions.session(profile);
                return session && session->state() == ProfileSession::State::Unlocked
                        ? engine.profiles()->context(profile)
                        : nullptr;
            }};
}

} // namespace wakaba
