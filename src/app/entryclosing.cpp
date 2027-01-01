// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "entryclosing.h"

#include "profileholders.h"

#include <algorithm>
#include <utility>

namespace wakaba {

using LockProgress = ProfileSession::LockProgress;
using LockReason = ProfileSession::LockReason;

EntryClosing::EntryClosing(OpenEntries &entries, ProfileHolders &holders, ProfileSessions &sessions,
                           QObject *parent)
    : QObject(parent), m_entries(entries), m_holders(holders), m_sessions(sessions)
{
    connect(&m_entries, &OpenEntries::ended, this, [this](const Entry &entry) {
        // It was locked by something else, or its window is gone. It has nothing to say now.
        if (m_isAsking && entry.id == m_asked) {
            m_asked = 0;
            nextLater();
        }
        leaveWindowsLater();
    });
    connect(&m_sessions, &ProfileSessions::sessionChanged, this, &EntryClosing::noteLocks);
}

void EntryClosing::closeEntry(qint64 entry)
{
    const Entry *found = m_entries.entry(entry);
    if (found && found->kind != EntryKind::NoProfile)
        want({.entries = {entry}});
}

void EntryClosing::lockAll()
{
    want({.allProfiles = true});
}

void EntryClosing::closeWindow(qint64 window)
{
    if (!m_entries.windows().contains(window))
        return;
    if (!isLeaving(window))
        want({.windows = {window}});
    else if (!m_saidFailed.isEmpty())
        emit unfinished(window);
}

void EntryClosing::quit()
{
    want({.allWindows = true});
}

void EntryClosing::want(const Wish &wish)
{
    if (!m_isAsking) {
        begin(wish);
        return;
    }
    if (wish.allWindows) {
        // All that has agreed stays agreed, and what is asked now is part of it, also in a window
        // that is leaving already.
        m_wish = {.entries = m_wish.entries, .allWindows = true};
        m_waiting.clear();
        if (!m_asked)
            nextLater();
    } else if (wish != m_wish && !m_wish.allWindows && !m_waiting.contains(wish)) {
        m_waiting.append(wish);
    }
    if (m_asked)
        emit questionWanted(m_asked);
}

void EntryClosing::begin(const Wish &wish)
{
    m_isAsking = true;
    m_wish = wish;
    m_round = QString::number(++m_rounds);
    nextLater();
}

bool EntryClosing::isLeaving(WindowId window) const
{
    return std::any_of(m_leaving.begin(), m_leaving.end(),
                       [&](const Leaving &leaving) { return leaving.window == window; });
}

bool EntryClosing::isAskedIn(WindowId window) const
{
    const auto entries = m_entries.inWindow(window);
    return m_isAsking && std::any_of(entries.begin(), entries.end(), [this](const Entry &entry) {
               return entry.id == m_asked || m_pages.contains(entry.id)
                       || m_wish.entries.contains(entry.id);
           });
}

QList<WindowId> EntryClosing::windowsToClose() const
{
    QList<WindowId> windows = m_entries.windows();
    windows.removeIf([this](WindowId window) {
        // One that has agreed already isn't asked again.
        return isLeaving(window) || !(m_wish.allWindows || m_wish.windows.contains(window));
    });
    return windows;
}

QList<WindowId> EntryClosing::windowsInOrder() const
{
    QList<WindowId> windows = m_entries.windows();
    std::reverse(windows.begin(), windows.end());
    if (const auto used = windows.indexOf(m_used); used > 0)
        windows.move(used, 0);
    return windows;
}

QList<Entry> EntryClosing::concerned() const
{
    QList<Entry> result;
    const auto windows = windowsInOrder();
    const auto closing = windowsToClose();
    // Windows that are leaving have agreed, but not what was opened in them since.
    const auto opened = m_wish.allWindows ? openedSinceAgreeing() : QList<EntryId>();
    for (const WindowId window : windows) {
        const auto entries = m_entries.inWindow(window);
        for (const Entry &entry : entries) {
            if (closing.contains(window) || m_wish.entries.contains(entry.id)
                || opened.contains(entry.id)
                || (m_wish.allProfiles && entry.kind == EntryKind::Profile))
                result.append(entry);
        }
    }
    return result;
}

void EntryClosing::nextLater()
{
    if (std::exchange(m_nextQueued, true))
        return;
    QMetaObject::invokeMethod(
            this,
            [this] {
                m_nextQueued = false;
                next();
            },
            Qt::QueuedConnection);
}

void EntryClosing::next()
{
    if (!m_isAsking || m_asked)
        return;
    // All pages before any download, also those of a place that was opened meanwhile.
    const auto entries = concerned();
    for (const auto &[agreed, ask] : {std::pair(&m_pages, &EntryClosing::pagesRequested),
                                      std::pair(&m_downloads, &EntryClosing::downloadsRequested)}) {
        for (const Entry &entry : entries) {
            if (agreed->contains(entry.id))
                continue;
            m_asked = entry.id;
            emit(this->*ask)(entry.id, m_round);
            return;
        }
    }
    commit();
}

void EntryClosing::agree(EntryId entry, const QString &round, QSet<EntryId> &agreed)
{
    if (!m_isAsking || round != m_round || entry != m_asked)
        return;
    agreed.insert(entry);
    m_asked = 0;
    nextLater();
}

void EntryClosing::pagesReady(qint64 entry, const QString &round)
{
    if (!m_pages.contains(entry))
        agree(entry, round, m_pages);
}

void EntryClosing::downloadsReady(qint64 entry, const QString &round)
{
    if (m_pages.contains(entry))
        agree(entry, round, m_downloads);
}

void EntryClosing::refused(qint64 entry, const QString &round)
{
    if (m_isAsking && round == m_round && (entry == m_asked || m_pages.contains(entry))) {
        giveUp();
        return;
    }
    // It had agreed, but its window still waits for a lock.
    const Entry *found = m_entries.entry(entry);
    const bool wasAgreed = std::any_of(m_leaving.begin(), m_leaving.end(), [&](const Leaving &one) {
        return found && one.window == found->window && one.round == round;
    });
    if (!wasAgreed)
        return;
    QList<Leaving> together = m_leaving;
    together.removeIf([&](const Leaving &one) { return one.round != round; });
    stayIn(together);
}

void EntryClosing::forgetRound()
{
    m_isAsking = false;
    m_wish = {};
    m_round.clear();
    m_asked = 0;
    m_pages.clear();
    m_downloads.clear();
}

void EntryClosing::giveUp()
{
    const auto entries = concerned();
    forgetRound();
    m_waiting.clear();
    for (const Entry &entry : entries)
        emit resetRequested(entry.id);
    // One that was opened while its window waited for a lock: the window stays with it.
    QList<Leaving> staying = m_leaving;
    staying.removeIf([&](const Leaving &one) {
        return std::none_of(entries.begin(), entries.end(),
                            [&](const Entry &entry) { return entry.window == one.window; });
    });
    if (staying.isEmpty())
        emit stayed();
    else
        stayIn(staying);
    // Others may have waited for the answer.
    leaveWindowsLater();
    settleLater();
}

void EntryClosing::settleLater()
{
    QMetaObject::invokeMethod(
            this,
            [this] {
                if (!isBusy())
                    emit settled();
            },
            Qt::QueuedConnection);
}

void EntryClosing::showQuestion()
{
    if (m_asked)
        emit questionWanted(m_asked);
    else if (!m_leaving.isEmpty() && !m_saidFailed.isEmpty())
        emit unfinished(m_leaving.first().window);
}

void EntryClosing::commit()
{
    const auto entries = concerned();
    const auto windows = windowsToClose();
    const bool allProfiles = std::exchange(m_wish.allProfiles, false);
    const QString round = m_round;
    forgetRound();
    for (const WindowId window : windows) {
        Leaving leaving{window, round};
        for (const Entry &entry : entries) {
            if (entry.window == window)
                leaving.agreed.insert(entry.id);
        }
        m_leaving.append(leaving);
    }

    // What else is in a closing window stays until it goes, because it may have to wait.
    QList<EntryId> closed;
    QList<EntryId> locked;
    for (const Entry &entry : entries) {
        const bool closes = windows.contains(entry.window);
        if (closes && entry.kind != EntryKind::Profile)
            continue;
        const auto holders = m_entries.ofProfile(entry.profile);
        const bool isLocked = std::all_of(holders.begin(), holders.end(), [&](const Entry &holder) {
            return std::any_of(entries.begin(), entries.end(),
                               [&](const Entry &ending) { return ending.id == holder.id; });
        });
        // A window that waits for the lock shows how that goes.
        (allProfiles || (closes && isLocked) ? locked : closed).append(entry.id);
    }
    m_entries.end(closed, OpenEntries::End::Closed);
    m_entries.end(locked, OpenEntries::End::Locked);
    // Only now: nothing of these profiles is shown in any window any more.
    if (allProfiles)
        m_sessions.lockAll(LockReason::Kid);
    else
        m_holders.lockUnheld(windows.isEmpty() ? LockReason::Kid : LockReason::Closing);
    leaveWindowsLater();
    if (!m_waiting.isEmpty())
        begin(m_waiting.takeFirst());
    settleLater();
}

void EntryClosing::leaveWindowsLater()
{
    if (!m_leaving.isEmpty())
        QMetaObject::invokeMethod(this, &EntryClosing::leaveWindows, Qt::QueuedConnection);
}

void EntryClosing::leaveWindows()
{
    m_leaving.removeIf([this](const Leaving &leaving) {
        return !m_entries.windows().contains(leaving.window);
    });
    settleLater();
    if (m_leaving.isEmpty() || !m_holders.unheld().isEmpty())
        return;
    // While the window waited, the kid could still open Guest or a profile in it.
    if (const auto unasked = openedSinceAgreeing(); !unasked.isEmpty()) {
        // An answer that is still to come leads back here.
        if (!m_isAsking)
            begin({.entries = unasked});
        return;
    }
    closeAnyway();
}

QList<EntryId> EntryClosing::openedSinceAgreeing() const
{
    QList<EntryId> opened;
    for (const Leaving &leaving : m_leaving) {
        const auto entries = m_entries.inWindow(leaving.window);
        for (const Entry &entry : entries) {
            if (!leaving.agreed.contains(entry.id))
                opened.append(entry.id);
        }
    }
    return opened;
}

void EntryClosing::closeAnyway()
{
    const auto leaving = std::exchange(m_leaving, {});
    for (const Leaving &one : leaving)
        emit windowClosed(one.window);
    settleLater();
}

void EntryClosing::stay()
{
    stayIn(QList(m_leaving));
}

void EntryClosing::stayIn(const QList<Leaving> &windows)
{
    // What is asked there now goes with the question, and what it was asked for with that.
    const bool isAsked = std::any_of(windows.begin(), windows.end(),
                                     [this](const Leaving &one) { return isAskedIn(one.window); });
    if (isAsked)
        giveUp();
    QList<Leaving> left = windows;
    left.removeIf([this](const Leaving &one) { return !isLeaving(one.window); });
    if (left.isEmpty())
        return;
    for (const Leaving &staying : std::as_const(left)) {
        m_leaving.removeIf(
                [&](const Leaving &leaving) { return leaving.window == staying.window; });
        const auto entries = m_entries.inWindow(staying.window);
        for (const Entry &entry : entries)
            emit resetRequested(entry.id);
    }
    emit stayed();
    settleLater();
}

void EntryClosing::noteLocks(const QUuid &profile)
{
    const ProfileSession *session = m_sessions.sessionForLock(profile);
    if (!session || session->lockProgress() != LockProgress::Failed) {
        m_saidFailed.remove(profile);
        leaveWindowsLater();
    } else if (!m_saidFailed.contains(profile)) {
        m_saidFailed.insert(profile);
        if (!m_leaving.isEmpty())
            emit unfinished(m_leaving.first().window);
    }
}

} // namespace wakaba
