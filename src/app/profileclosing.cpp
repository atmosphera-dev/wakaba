// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profileclosing.h"

#include "idtext.h"

#include <utility>

namespace wakaba {

bool ProfileClosing::request(QList<ProfileIdentity> profiles, Goal goal)
{
    if (m_phase != Idle)
        return false;
    ++m_request;
    m_profiles = std::move(profiles);
    m_goal = goal;
    m_row = 0;
    m_awaiting = false;
    m_locked.clear();
    m_failed.clear();
    m_retired.clear();
    setPhase(Pages);
    queueNext();
    return true;
}

void ProfileClosing::setPhase(Phase phase)
{
    if (m_phase == phase)
        return;
    m_phase = phase;
    emit phaseChanged();
}

void ProfileClosing::queueNext()
{
    if (m_nextQueued)
        return;
    m_nextQueued = true;
    QMetaObject::invokeMethod(
            this,
            [this, request = m_request] {
                if (request != m_request)
                    return;
                m_nextQueued = false;
                next();
            },
            Qt::QueuedConnection);
}

void ProfileClosing::next()
{
    if ((m_phase != Pages && m_phase != Downloads) || m_awaiting)
        return;
    while (m_row < m_profiles.size() && m_retired.contains(m_profiles.at(m_row).id))
        ++m_row;
    if (m_row == m_profiles.size()) {
        m_row = 0;
        if (m_phase == Pages) {
            setPhase(Downloads);
            queueNext();
        } else {
            setPhase(Prepared);
            emit prepared();
        }
        return;
    }
    const ProfileIdentity profile = m_profiles.at(m_row);
    m_awaiting = true;
    if (m_phase == Pages)
        emit pagesRequested(idToText(profile.id), profile.generation, round());
    else
        emit downloadsRequested(idToText(profile.id), profile.generation, round());
}

bool ProfileClosing::isCurrent(const QString &id, const QString &generation,
                               const QString &request) const
{
    return request == round() && m_awaiting && m_row < m_profiles.size()
            && idToText(m_profiles.at(m_row).id) == id
            && m_profiles.at(m_row).generation == generation;
}

void ProfileClosing::pagesReady(const QString &id, const QString &generation,
                                const QString &request)
{
    if (m_phase != Pages || !isCurrent(id, generation, request))
        return;
    m_awaiting = false;
    ++m_row;
    queueNext();
}

void ProfileClosing::downloadsReady(const QString &id, const QString &generation,
                                    const QString &request)
{
    if (m_phase != Downloads || !isCurrent(id, generation, request))
        return;
    m_awaiting = false;
    ++m_row;
    queueNext();
}

void ProfileClosing::refused(const QString &id, const QString &generation, const QString &request)
{
    const ProfileIdentity profile{QUuid(id), generation};
    if ((m_phase == Pages || m_phase == Downloads || m_phase == Prepared) && request == round()
        && m_profiles.contains(profile) && !m_retired.contains(profile.id))
        cancel();
}

void ProfileClosing::cancel()
{
    if (m_phase != Pages && m_phase != Downloads && m_phase != Prepared)
        return;
    ++m_request;
    m_nextQueued = false;
    m_awaiting = false;
    const auto profiles = std::exchange(m_profiles, {});
    setPhase(Idle);
    for (const auto &profile : profiles)
        emit resetRequested(idToText(profile.id), profile.generation);
    emit stayed();
}

void ProfileClosing::ownerRetired(const ProfileIdentity &profile)
{
    if (m_phase != Pages && m_phase != Downloads && m_phase != Prepared)
        return;
    if (!m_profiles.contains(profile))
        return;
    m_retired.insert(profile.id);
    if (m_row < m_profiles.size() && m_profiles.at(m_row) == profile)
        m_awaiting = false;
    if (m_phase != Prepared && !m_awaiting)
        queueNext();
}

void ProfileClosing::commit()
{
    if (m_phase != Prepared)
        return;
    setPhase(Locking);
    // Retire every surface before the first native lock is requested.
    const auto profiles = m_profiles;
    for (const auto &profile : profiles) {
        if (!m_retired.contains(profile.id))
            emit retirementRequested(idToText(profile.id), profile.generation);
    }
    for (const auto &profile : profiles)
        emit lockRequested(idToText(profile.id), profile.generation);
    if (profiles.isEmpty()) {
        setPhase(Idle);
        emit finished();
    }
}

void ProfileClosing::lockAnswered(const ProfileIdentity &profile, bool locked)
{
    if ((m_phase != Locking && m_phase != Unfinished) || !m_profiles.contains(profile)
        || m_locked.contains(profile.id))
        return;
    if (!locked) {
        m_failed.insert(profile.id);
        setPhase(Unfinished);
        emit unfinished();
        return;
    }
    m_locked.insert(profile.id);
    m_failed.remove(profile.id);
    if (m_locked.size() == m_profiles.size()) {
        m_profiles.clear();
        setPhase(Idle);
        emit finished();
    } else if (m_failed.isEmpty()) {
        setPhase(Locking);
    }
}

void ProfileClosing::retry()
{
    if (m_phase != Unfinished)
        return;
    const auto failed = std::exchange(m_failed, {});
    setPhase(Locking);
    for (const auto &profile : m_profiles) {
        if (failed.contains(profile.id))
            emit lockRequested(idToText(profile.id), profile.generation);
    }
}

void ProfileClosing::abandon()
{
    if (m_phase == Unfinished && closingWindow())
        emit abandoned();
}

bool ProfileClosing::closeWhenFinished()
{
    if (m_phase != Locking && m_phase != Unfinished)
        return false;
    m_goal = Goal::CloseWindow;
    emit phaseChanged();
    return true;
}

} // namespace wakaba
