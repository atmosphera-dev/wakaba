// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>

#include <functional>

class QUuid;

namespace wakaba {

class BrowsingContext;
class ProfileSessions;

// Gives each unlocked profile the page that its new tabs begin with, as it comes: with its handle
// and its picture, also after those were changed. What somebody saved instead comes with the
// settings of the profile.
class StartPages : public QObject
{
    Q_OBJECT

public:
    // The pages of an unlocked profile; null for all others.
    using ContextOf = std::function<BrowsingContext *(const QUuid &profile)>;

    // The sessions must outlive this object.
    StartPages(const ProfileSessions &sessions, ContextOf contextOf, QObject *parent = nullptr);

    // To be called when a profile was unlocked.
    void update();

private:
    const ProfileSessions &m_sessions;
    const ContextOf m_contextOf;
};

} // namespace wakaba
