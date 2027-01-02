// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "autolock.h"
#include "siterules.h"

#include <QUuid>

#include <optional>

namespace wakaba {

// What the kid chose for one profile.
struct ProfileSettings
{
    AutoLock autoLock;
    // Whether to say that a site tried to open another page. Everything else that is
    // blocked is always shown.
    bool popupNotice = true;
    // Whether the source is beside the page when the profile is opened in a window. The menu
    // changes that for the window, and not here.
    bool showSource = true;
    // Whether names in .home are computers at home; see withHomeDomains().
    bool homeDomains = false;
    // The line between an element and its source.
    bool connectorLines = true;
    // The page that a new tab begins with, as HTML. Empty for the one that comes with Wakaba.
    QString startPage;
    // The sites that never open in this profile, and those that do when no others may.
    SiteLists sites;

    bool operator==(const ProfileSettings &) const = default;
};

// Keeps the settings of the profiles, each inside its profile and encrypted like
// everything else there. So they can only be read and changed while it is unlocked.
class ProfileSettingsStore
{
public:
    virtual ~ProfileSettingsStore() = default;

    // Returns nothing for a profile that is not unlocked.
    virtual std::optional<ProfileSettings> settings(const QUuid &id) const = 0;
    // Returns false when the settings are as they were before.
    virtual bool setSettings(const QUuid &id, const ProfileSettings &settings) = 0;
};

} // namespace wakaba
