// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "place.h"

#include "idtext.h"
#include "profileregistry.h"

namespace wakaba {

using namespace Qt::StringLiterals;

namespace {

const QString noProfileId = u"none"_s;
const QString guestId = u"guest"_s;

} // namespace

QString idOf(const Place &place)
{
    switch (place.kind) {
    case EntryKind::NoProfile:
        return noProfileId;
    case EntryKind::Guest:
        return guestId;
    case EntryKind::Profile:
        break;
    }
    return idToText(place.profile);
}

std::optional<Place> placeFrom(const QString &id)
{
    if (id == noProfileId)
        return Place{EntryKind::NoProfile};
    if (id == guestId)
        return Place{EntryKind::Guest};
    const auto profile = idFromText(id);
    return profile ? std::optional(Place{EntryKind::Profile, *profile}) : std::nullopt;
}

std::optional<Place> placeIn(const ProfileRegistry &registry, const QString &id)
{
    const auto place = placeFrom(id);
    if (place && place->kind == EntryKind::Profile && !registry.profile(place->profile))
        return std::nullopt;
    return place;
}

} // namespace wakaba
