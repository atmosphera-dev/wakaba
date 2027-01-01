// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "openentries.h"

namespace wakaba {

class Engine;
class ProfileSessions;

// The contexts of the engine: a new one for each No profile and each Guest, and that of a
// profile while it is unlocked. Both must outlive the entries.
EntryContexts entryContexts(Engine &engine, const ProfileSessions &sessions);

} // namespace wakaba
