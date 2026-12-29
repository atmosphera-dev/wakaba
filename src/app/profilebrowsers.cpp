// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profilebrowsers.h"

#include "alloyprofilebackend.h"
#include "idtext.h"
#include "profilescontroller.h"
#include "profilesessions.h"
#include "profilesettingseditor.h"
#include "siterecordsmodel.h"

#include <algorithm>
#include <utility>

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
    controller.setLockDispatch([self = QPointer(this)](const QUuid &id) {
        if (self)
            self->requestLocks(id, ProfileClosing::Goal::LockProfiles);
    });
    connect(&m_closing, &ProfileClosing::retirementRequested, this, &ProfileBrowsers::retire);
    connect(&m_closing, &ProfileClosing::lockRequested, this, &ProfileBrowsers::lockRequested);
    connect(&m_closing, &ProfileClosing::prepared, this, [this] {
        if (!m_closing.closingWindow())
            m_closing.commit();
    });
    connect(&m_closing, &ProfileClosing::stayed, this, &ProfileBrowsers::update);
    connect(&m_closing, &ProfileClosing::abandoned, this, &ProfileBrowsers::lockTheRest);
    connect(&sessions, &ProfileSessions::sessionChanged, this, &ProfileBrowsers::observeLocks);
    update();
}

ProfileBrowsers::~ProfileBrowsers()
{
    for (const Row &row : std::as_const(m_rows)) {
        row.records->retire();
        row.settings->retire();
    }
}

void ProfileBrowsers::prepareClose()
{
    m_controller.cancelPendingCreate();
    requestLocks({}, ProfileClosing::Goal::CloseWindow);
}

bool ProfileBrowsers::hasOpenProfiles() const
{
    return !m_sessions.profilesToLock().isEmpty();
}

// The window closes although a lock isn't finished. Another profile that was unlocked
// meanwhile must not stay open behind it.
void ProfileBrowsers::lockTheRest()
{
    const auto open = m_sessions.profilesToLock();
    for (const QUuid &id : open) {
        const bool isTarget =
                m_lockTargets.contains({id, QString::number(m_generations.value(id))});
        if (auto *session = m_sessions.sessionForLock(id); session && !isTarget)
            session->lock(ProfileSession::LockReason::Closing);
    }
}

void ProfileBrowsers::noteActivity()
{
    const int row = selectedRow();
    if (row >= 0 && m_rows.at(row).context)
        m_rows.at(row).context->noteActivity();
}

void ProfileBrowsers::requestLocks(const QUuid &id, ProfileClosing::Goal goal)
{
    if (m_closing.phase() == ProfileClosing::Unfinished
        && goal == ProfileClosing::Goal::LockProfiles) {
        m_closing.retry();
        return;
    }
    if (m_closing.phase() != ProfileClosing::Idle)
        return;
    QList<ProfileIdentity> targets;
    for (const QUuid &profile : m_sessions.profilesToLock()) {
        if (!id.isNull() && profile != id)
            continue;
        targets.append({profile, QString::number(m_generations.value(profile))});
    }
    m_lockTargets = targets;
    m_closing.request(std::move(targets), goal);
}

void ProfileBrowsers::retire(const QString &id, const QString &generation)
{
    const QUuid uuid(id);
    const int row = rowOf(uuid);
    if (row < 0 || QString::number(m_rows.at(row).generation) != generation)
        return;
    retireRow(row, true);
    emit selectionChanged();
}

void ProfileBrowsers::retireRow(int row, bool graceful)
{
    const Row old = m_rows.at(row);
    const ProfileIdentity identity{old.id, QString::number(old.generation)};
    if (graceful)
        m_retiredContexts[old.id] = old.context;
    emit retiring(idToText(old.id), identity.generation);
    if (!graceful)
        m_closing.ownerRetired(identity);
    old.records->retire();
    old.settings->retire();
    beginRemoveRows({}, row, row);
    m_rows.removeAt(row);
    endRemoveRows();
    old.records->deleteLater();
    old.settings->deleteLater();
}

void ProfileBrowsers::lockRequested(const QString &id, const QString &generation)
{
    const QUuid uuid(id);
    if (QString::number(m_generations.value(uuid)) != generation) {
        m_closing.lockAnswered({uuid, generation}, false);
        return;
    }
    auto *session = m_sessions.sessionForLock(uuid);
    if (!session || session->state() == ProfileSession::State::Locked) {
        m_closing.lockAnswered({uuid, generation}, true);
        return;
    }
    session->lock(m_closing.closingWindow() ? ProfileSession::LockReason::Closing
                                            : ProfileSession::LockReason::Kid);
    observeLocks();
}

void ProfileBrowsers::observeLocks()
{
    const auto targets = m_lockTargets;
    for (const auto &target : targets) {
        if (QString::number(m_generations.value(target.id)) != target.generation)
            continue;
        const auto *session = m_sessions.sessionForLock(target.id);
        if (!session || session->state() == ProfileSession::State::Locked)
            m_closing.lockAnswered(target, true);
        else if (session->state() == ProfileSession::State::Locking
                 && session->lockProgress() == ProfileSession::LockProgress::Failed)
            m_closing.lockAnswered(target, false);
    }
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
    case RecordsRole:
        return QVariant::fromValue(row.records);
    case SettingsRole:
        return QVariant::fromValue(row.settings);
    }
    return {};
}

QHash<int, QByteArray> ProfileBrowsers::roleNames() const
{
    return {{ProfileIdRole, "profileId"},
            {GenerationRole, "generation"},
            {ContextRole, "context"},
            {RecordsRole, "records"},
            {SettingsRole, "settings"}};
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

ProfileBrowsers::Row ProfileBrowsers::makeRow(const QUuid &id)
{
    Row row{id, ++m_generations[id], m_backend.context(id),
            new SiteRecordsModel(m_backend, id, this),
            new ProfileSettingsEditor(m_backend, id, this)};
    connect(row.context, &BrowsingContext::readyChanged, row.settings,
            &ProfileSettingsEditor::reload);
    connect(row.settings, &ProfileSettingsEditor::changed, this,
            [this, id, generation = row.generation] { refreshRowSettings(id, generation); });
    return row;
}

void ProfileBrowsers::refreshRowSettings(const QUuid &id, quint64 generation)
{
    const int index = rowOf(id);
    if (index < 0)
        return;
    const Row &row = m_rows.at(index);
    if (row.generation == generation && row.context == m_backend.context(id)
        && row.settings->available())
        m_controller.refreshSettings(id);
}

void ProfileBrowsers::update()
{
    QList<QUuid> ids;
    for (const Profile &profile : m_sessions.registry().profiles()) {
        const ProfileSession *session = m_sessions.session(profile.id);
        // An unlock that was in flight at preparation has no browsing owner
        // to consent. Keep it unexposed until this transaction ends.
        const bool openingTarget = m_closing.phase() != ProfileClosing::Idle
                && rowOf(profile.id) < 0
                && m_lockTargets.contains(
                        {profile.id, QString::number(m_generations.value(profile.id))});
        if (session && session->state() == ProfileSession::State::Unlocked
            && m_backend.context(profile.id)
            && m_retiredContexts.value(profile.id) != m_backend.context(profile.id)
            && !openingTarget) {
            ids.append(profile.id);
        }
    }
    for (int row = int(m_rows.size()) - 1; row >= 0; --row) {
        const Row &old = m_rows.at(row);
        if (!ids.contains(old.id) || old.context != m_backend.context(old.id)) {
            retireRow(row, false);
        }
    }
    for (int row = 0; row < ids.size(); ++row) {
        const QUuid id = ids.at(row);
        const int before = rowOf(id);
        if (before < 0) {
            beginInsertRows({}, row, row);
            m_rows.insert(row, makeRow(id));
            endInsertRows();
            refreshRowSettings(id, m_rows.at(row).generation);
        } else if (before != row) {
            beginMoveRows({}, before, before, {}, row);
            m_rows.move(before, row);
            endMoveRows();
        }
    }
    emit selectionChanged();
}

} // namespace wakaba
