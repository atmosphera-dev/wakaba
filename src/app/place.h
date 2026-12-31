// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "openentries.h"

#include <QString>
#include <QUuid>

#include <optional>

namespace wakaba {

class ProfileRegistry;

// A place of the bar, whether it is open in a window or not.
struct Place
{
    EntryKind kind = EntryKind::NoProfile;
    // Null for the other kinds.
    QUuid profile = {};

    bool operator==(const Place &) const = default;
};

// How other programs name it: "none", "guest", or the id of a profile, which stays the same
// when that is renamed.
QString idOf(const Place &place);
// Nothing for a text that can't be an id. Whether there is such a profile is another question.
std::optional<Place> placeFrom(const QString &id);
// The place with this id, if it exists.
std::optional<Place> placeIn(const ProfileRegistry &registry, const QString &id);

} // namespace wakaba
