// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "contexts.h"
#include "profileclosing.h"

#include <QAbstractListModel>
#include <QHash>
#include <QPointer>
#include <QUuid>
#include <QtQmlIntegration/qqmlintegration.h>

namespace wakaba {

class AlloyProfileBackend;
class ProfileSessions;
class ProfilesController;
class SiteRecordsModel;
class ProfileSettingsEditor;

// The live browsing owners, not the profile column's persistent metadata.
// A row lasts for exactly one unlocked context generation.
class ProfileBrowsers : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("It belongs to the application's profile services")
    Q_PROPERTY(int selectedRow READ selectedRow NOTIFY selectionChanged)
    Q_PROPERTY(wakaba::ProfileClosing *closing READ closing CONSTANT)

public:
    enum Role {
        ProfileIdRole = Qt::UserRole + 1,
        GenerationRole,
        ContextRole,
        RecordsRole,
        SettingsRole
    };
    Q_ENUM(Role)

    // All three services must outlive the model.
    ProfileBrowsers(ProfileSessions &sessions, AlloyProfileBackend &backend,
                    ProfilesController &controller, QObject *parent = nullptr);
    ~ProfileBrowsers() override;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int selectedRow() const;
    ProfileClosing *closing() { return &m_closing; }
    Q_INVOKABLE void prepareClose();
    // Whether a profile is not locked, for whatever reason.
    Q_INVOKABLE bool hasOpenProfiles() const;
    Q_INVOKABLE void retire(const QString &id, const QString &generation);
    void noteActivity();

signals:
    void selectionChanged();
    void retiring(const QString &id, const QString &generation);

private:
    struct Row
    {
        QUuid id;
        quint64 generation;
        QPointer<BrowsingContext> context;
        SiteRecordsModel *records;
        ProfileSettingsEditor *settings;
    };

    int rowOf(const QUuid &id) const;
    Row makeRow(const QUuid &id);
    void refreshRowSettings(const QUuid &id, quint64 generation);
    void retireRow(int row, bool graceful);
    void update();
    void requestLocks(const QUuid &id, ProfileClosing::Goal goal);
    void lockRequested(const QString &id, const QString &generation);
    void observeLocks();
    void lockTheRest();

    ProfileSessions &m_sessions;
    AlloyProfileBackend &m_backend;
    ProfilesController &m_controller;
    QList<Row> m_rows;
    QHash<QUuid, quint64> m_generations;
    QHash<QUuid, QPointer<BrowsingContext>> m_retiredContexts;
    QList<ProfileIdentity> m_lockTargets;
    ProfileClosing m_closing;
};

} // namespace wakaba
