// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "placelist.h"

#include "computersettings.h"
#include "profileicons.h"
#include "profilelistmodel.h"
#include "profilepicture.h"
#include "profileregistry.h"
#include "roundedpicture.h"

#include <QBuffer>
#include <QImage>

#include <algorithm>
#include <utility>

namespace wakaba {

using namespace Qt::StringLiterals;

PlaceList::PlaceList(const ProfileRegistry &registry, const ComputerSettings &computer,
                     QObject *parent)
    : QObject(parent), m_registry(registry), m_computer(computer), m_shown(shown())
{
    connect(&m_registry, &ProfileRegistry::changed, this, &PlaceList::look);
    connect(&m_computer, &ComputerSettings::changed, this, &PlaceList::look);
}

ListedPlaces PlaceList::places() const
{
    ListedPlaces places{{idOf({EntryKind::NoProfile}), u"none"_s, tr("No profile")},
                        {idOf({EntryKind::Guest}), u"guest"_s, tr("Guest")}};
    const auto profiles = m_registry.profiles();
    for (const Profile &profile : profiles)
        places.append({idOf({EntryKind::Profile, profile.id}), u"profile"_s, profile.handle});
    return places;
}

QUrl PlaceList::pictureOf(const Place &place, int size) const
{
    const ProfileIcons icons;
    switch (place.kind) {
    case EntryKind::NoProfile:
        return icons.picture(m_computer.noProfileIcon(), size);
    case EntryKind::Guest:
        return icons.picture(m_computer.guestIcon(), size);
    case EntryKind::Profile:
        break;
    }
    const auto profile = m_registry.profile(place.profile);
    if (!profile)
        return {};
    // An icon counts before a picture, as in the bar.
    const QUrl icon = icons.picture(profile->iconId, size);
    return !icon.isEmpty()               ? icon
            : profile->picture.isEmpty() ? ProfileListModel::defaultPicture()
                                         : QUrl::fromLocalFile(profile->picture);
}

std::optional<QByteArray> PlaceList::picture(const QString &id, int size) const
{
    const auto place = placeIn(m_registry, id);
    if (!place)
        return std::nullopt;
    const int side = std::clamp(size, 1, ProfilePicture::side);
    QUrl source = pictureOf(*place, side);
    QImage picture = loadPicture(source, {side, side});
    // Its file is damaged, or was just replaced.
    if (picture.isNull())
        picture = loadPicture(ProfileListModel::defaultPicture(), {side, side});
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    // A new image carries no texts that were in the file.
    QImage(picture).convertToFormat(QImage::Format_ARGB32).save(&buffer, "PNG");
    return png;
}

PlaceList::Shown PlaceList::shown() const
{
    Shown now{.places = places(), .pictures = {}};
    for (const ListedPlace &place : std::as_const(now.places))
        now.pictures.append(pictureOf(*placeFrom(place.id), ProfilePicture::side));
    return now;
}

void PlaceList::look()
{
    if (const Shown before = std::exchange(m_shown, shown()); before != m_shown)
        emit changed();
}

} // namespace wakaba
