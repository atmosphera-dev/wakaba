// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "profilesessions.h"

#include <QAbstractListModel>
#include <QList>
#include <QString>
#include <QUrl>
#include <QUuid>

namespace wakaba {

// The profiles as the interface shows them.
class ProfileListModel : public QAbstractListModel
{
    Q_OBJECT

public:
    enum Role {
        ProfileIdRole = Qt::UserRole + 1,
        HandleRole,
        // The address of the picture, which is the default one if there is no other.
        PictureRole,
        // A ProfileSession::State.
        StateRole,
        // A ProfileSession::LockReason.
        LockReasonRole,
        // Whether nothing of the profile can be shown. True for everything but Unlocked.
        LockedRole,
        // A ProfileSession::LockProgress.
        LockProgressRole,
        IconIdRole,
    };
    Q_ENUM(Role)

    // The sessions must outlive this object.
    explicit ProfileListModel(const ProfileSessions &sessions, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    static QUrl defaultPicture();

private:
    struct Row
    {
        QUuid id;
        QString handle;
        QUrl picture;
        QString iconId;
        ProfileSession::State state = ProfileSession::State::Locked;
        ProfileSession::LockReason lockReason = ProfileSession::LockReason::None;
        ProfileSession::LockProgress lockProgress = ProfileSession::LockProgress::Done;

        bool isLocked() const { return state != ProfileSession::State::Unlocked; }
    };

    QList<Row> currentRows() const;
    int rowOf(const QUuid &id) const;
    // Changes only the rows that are different now.
    void update();
    void updateRow(int row, const Row &now);

    const ProfileSessions &m_sessions;
    QList<Row> m_rows;
};

} // namespace wakaba
