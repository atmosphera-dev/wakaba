// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profilelistmodel.h"

#include <algorithm>

using namespace Qt::StringLiterals;

namespace wakaba {

ProfileListModel::ProfileListModel(const ProfileSessions &sessions, QObject *parent)
    : QAbstractListModel(parent), m_sessions(sessions), m_rows(currentRows())
{
    connect(&m_sessions, &ProfileSessions::profilesChanged, this, &ProfileListModel::update);
    connect(&m_sessions, &ProfileSessions::sessionChanged, this, &ProfileListModel::update);
}

int ProfileListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant ProfileListModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
        return {};

    const Row &row = m_rows.at(index.row());
    switch (role) {
    case ProfileIdRole:
        return row.id;
    case HandleRole:
        return row.handle;
    case PictureRole:
        return row.picture;
    case IconIdRole:
        return row.iconId;
    case StateRole:
        return QVariant::fromValue(row.state);
    case LockReasonRole:
        return QVariant::fromValue(row.lockReason);
    case LockedRole:
        return row.isLocked();
    case LockProgressRole:
        // As a number, because delegates in QML ask for one.
        return int(row.lockProgress);
    }
    return {};
}

QHash<int, QByteArray> ProfileListModel::roleNames() const
{
    return {
            {ProfileIdRole, "profileId"},       {HandleRole, "handle"},
            {PictureRole, "picture"},           {StateRole, "state"},
            {LockReasonRole, "lockReason"},     {LockedRole, "locked"},
            {LockProgressRole, "lockProgress"}, {IconIdRole, "iconId"},
    };
}

QUrl ProfileListModel::defaultPicture()
{
    return QUrl(u"qrc:/wakaba/profiles/default.png"_s);
}

QList<ProfileListModel::Row> ProfileListModel::currentRows() const
{
    QList<Row> rows;
    for (const Profile &profile : m_sessions.registry().profiles()) {
        Row row{.id = profile.id,
                .handle = profile.handle,
                .picture = profile.picture.isEmpty() ? defaultPicture()
                                                     : QUrl::fromLocalFile(profile.picture),
                .iconId = profile.iconId};
        if (const ProfileSession *session = m_sessions.session(profile.id)) {
            row.state = session->state();
            row.lockReason = session->lockReason();
            row.lockProgress = session->lockProgress();
        }
        rows.append(row);
    }
    return rows;
}

int ProfileListModel::rowOf(const QUuid &id) const
{
    const auto found = std::find_if(m_rows.begin(), m_rows.end(),
                                    [&](const Row &row) { return row.id == id; });
    return found == m_rows.end() ? -1 : int(found - m_rows.begin());
}

void ProfileListModel::update()
{
    const QList<Row> now = currentRows();
    for (int row = int(m_rows.size()) - 1; row >= 0; --row) {
        const auto isSame = [&](const Row &other) { return other.id == m_rows.at(row).id; };
        if (std::none_of(now.begin(), now.end(), isSame)) {
            beginRemoveRows({}, row, row);
            m_rows.removeAt(row);
            endRemoveRows();
        }
    }
    // Rows before the current one are in place, so a known profile can only come up.
    for (int row = 0; row < now.size(); ++row) {
        const int before = rowOf(now.at(row).id);
        if (before < 0) {
            beginInsertRows({}, row, row);
            m_rows.insert(row, now.at(row));
            endInsertRows();
            continue;
        }
        if (before != row) {
            beginMoveRows({}, before, before, {}, row);
            m_rows.move(before, row);
            endMoveRows();
        }
        updateRow(row, now.at(row));
    }
}

void ProfileListModel::updateRow(int row, const Row &now)
{
    const Row before = m_rows.at(row);
    QList<int> roles;
    if (before.handle != now.handle)
        roles.append(HandleRole);
    if (before.picture != now.picture)
        roles.append(PictureRole);
    if (before.iconId != now.iconId)
        roles.append(IconIdRole);
    if (before.state != now.state)
        roles.append(StateRole);
    if (before.lockReason != now.lockReason)
        roles.append(LockReasonRole);
    if (before.isLocked() != now.isLocked())
        roles.append(LockedRole);
    if (before.lockProgress != now.lockProgress)
        roles.append(LockProgressRole);
    if (roles.isEmpty())
        return;
    m_rows[row] = now;
    emit dataChanged(index(row), index(row), roles);
}

} // namespace wakaba
