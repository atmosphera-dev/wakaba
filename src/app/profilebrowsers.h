// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "contexts.h"

#include <QAbstractListModel>
#include <QHash>
#include <QPointer>
#include <QUuid>
#include <QtQmlIntegration/qqmlintegration.h>

namespace wakaba {

class AlloyProfileBackend;
class ProfileSessions;
class ProfilesController;

// The live browsing owners, not the profile column's persistent metadata.
// A row lasts for exactly one unlocked context generation.
class ProfileBrowsers : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("It belongs to the application's profile services")
    Q_PROPERTY(int selectedRow READ selectedRow NOTIFY selectionChanged)

public:
    enum Role { ProfileIdRole = Qt::UserRole + 1, GenerationRole, ContextRole };
    Q_ENUM(Role)

    // All three services must outlive the model.
    ProfileBrowsers(ProfileSessions &sessions, AlloyProfileBackend &backend,
                    ProfilesController &controller, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int selectedRow() const;

signals:
    void selectionChanged();

private:
    struct Row
    {
        QUuid id;
        quint64 generation;
        QPointer<BrowsingContext> context;
    };

    int rowOf(const QUuid &id) const;
    void update();

    ProfileSessions &m_sessions;
    AlloyProfileBackend &m_backend;
    ProfilesController &m_controller;
    QList<Row> m_rows;
    QHash<QUuid, quint64> m_generations;
};

} // namespace wakaba
