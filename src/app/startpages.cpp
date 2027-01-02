// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "startpages.h"

#include "contexts.h"
#include "localpage.h"
#include "profileicons.h"
#include "profilesessions.h"
#include "roundedpicture.h"

#include <QBuffer>

#include <utility>

namespace wakaba {

// Twice as large as in the page, for fine screens.
static constexpr int pictureSize = 140;

static QByteArray pictureOf(const Profile &profile)
{
    const QUrl source = profile.picture.isEmpty()
            ? ProfileIcons().picture(profile.iconId, pictureSize)
            : QUrl::fromLocalFile(profile.picture);
    QByteArray png;
    QBuffer buffer(&png);
    return loadPicture(source, {pictureSize, pictureSize}).save(&buffer, "PNG") ? png
                                                                                : QByteArray();
}

StartPages::StartPages(const ProfileSessions &sessions, ContextOf contextOf, QObject *parent)
    : QObject(parent), m_sessions(sessions), m_contextOf(std::move(contextOf))
{
    connect(&sessions, &ProfileSessions::profilesChanged, this, &StartPages::update);
}

void StartPages::update()
{
    const auto profiles = m_sessions.registry().profiles();
    for (const Profile &profile : profiles) {
        if (BrowsingContext *context = m_contextOf(profile.id))
            context->setUsualStartPage(startPage(profile.handle).toUtf8(), pictureOf(profile));
    }
}

} // namespace wakaba
