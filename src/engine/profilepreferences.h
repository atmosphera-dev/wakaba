// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "profilesettings.h"

#include "include/cef_browser_process_handler.h"
#include "include/cef_preference.h"

#include <optional>

// The settings of a profile as preferences of its context. Alloy encrypts them
// together with the profile; in every other context they only exist in memory.
namespace wakaba::profilepreferences {

// To be called when Alloy asks for them.
void add(cef_preferences_type_t type, CefRawPtr<CefPreferenceRegistrar> registrar);

// Returns nothing if the preferences can't be read, for example after locking. An
// unknown value counts as the default, but not for the lists of sites: there it could open
// what should stay closed; see SiteLists::unreadable.
std::optional<ProfileSettings> read(CefRefPtr<CefPreferenceManager> preferences);

// Returns false when nothing was changed.
bool write(CefRefPtr<CefPreferenceManager> preferences, const ProfileSettings &settings);

} // namespace wakaba::profilepreferences
