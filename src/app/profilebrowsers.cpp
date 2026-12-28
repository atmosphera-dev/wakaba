// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profilebrowsers.h"

#include "alloyprofilebackend.h"
#include "idtext.h"
#include "profilescontroller.h"
#include "profilesessions.h"

#include <algorithm>

namespace wakaba {

ProfileBrowsers::ProfileBrowsers(ProfileSessions &sessions, AlloyProfileBackend &backend,
                                 ProfilesController &controller, QObject *parent)
    : QAbstractListModel(parent), m_sessions(sessions), m_backend(backend), m_controller(controller)
{
    connect(&sessions, &ProfileSessions::profilesChanged, this, &ProfileBrowsers::update);
    connect(&sessions, &ProfileSessions::sessionChanged, this, &ProfileBrowsers::update);
    connect(&backend, &AlloyProfileBackend::contextChanged, this, &ProfileBrowsers::update);
    connect(&controller, &ProfilesController::selectedChanged, this,
            &ProfileBrowsers::selectionChanged);
    update();
}

int ProfileBrowsers::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant ProfileBrowsers::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
        return {};
    const Row &row = m_rows.at(index.row());
    switch (role) {
    case ProfileIdRole:
        return idToText(row.id);
    case GenerationRole:
        // QML can retain the exact token without a JavaScript integer conversion.
        return QString::number(row.generation);
    case ContextRole:
        return QVariant::fromValue(row.context.data());
    }
    return {};
}

QHash<int, QByteArray> ProfileBrowsers::roleNames() const
{
    return {{ProfileIdRole, "profileId"}, {GenerationRole, "generation"}, {ContextRole, "context"}};
}

int ProfileBrowsers::rowOf(const QUuid &id) const
{
    const auto found = std::find_if(m_rows.begin(), m_rows.end(),
                                    [&](const Row &row) { return row.id == id; });
    return found == m_rows.end() ? -1 : int(found - m_rows.begin());
}

int ProfileBrowsers::selectedRow() const
{
    return rowOf(m_controller.selected());
}

void ProfileBrowsers::update()
{
    QList<QUuid> ids;
    for (const Profile &profile : m_sessions.registry().profiles()) {
        const ProfileSession *session = m_sessions.session(profile.id);
        if (session && session->state() == ProfileSession::State::Unlocked
            && m_backend.context(profile.id)) {
            ids.append(profile.id);
        }
    }
    for (int row = int(m_rows.size()) - 1; row >= 0; --row) {
        const Row &old = m_rows.at(row);
        if (!ids.contains(old.id) || old.context != m_backend.context(old.id)) {
            beginRemoveRows({}, row, row);
            m_rows.removeAt(row);
            endRemoveRows();
        }
    }
    for (int row = 0; row < ids.size(); ++row) {
        const QUuid id = ids.at(row);
        const int before = rowOf(id);
        if (before < 0) {
            beginInsertRows({}, row, row);
            m_rows.insert(row, {id, ++m_generations[id], m_backend.context(id)});
            endInsertRows();
        } else if (before != row) {
            beginMoveRows({}, before, before, {}, row);
            m_rows.move(before, row);
            endMoveRows();
        }
    }
    emit selectionChanged();
}

} // namespace wakaba
