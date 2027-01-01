// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "openentries.h"

#include <QSet>
#include <QString>
#include <QtQmlIntegration/qqmlintegration.h>

namespace wakaba {

class ProfileHolders;
class ProfileSessions;

// The one way in which anything is closed: a place in a window, a window, every profile, or
// the program. First the pages of all entries that will end are asked, then their downloads.
// When all have agreed, the entries end together, the profiles that no window holds any more
// are locked, and only then the windows go. If one doesn't agree, everything stays.
//
// Every answer names its entry and its round, so none counts for another window or for a later
// time. An entry that has agreed can take that back until its window is gone.
class EntryClosing : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("The program has one.")

public:
    // All of them must outlive this object.
    EntryClosing(OpenEntries &entries, ProfileHolders &holders, ProfileSessions &sessions,
                 QObject *parent = nullptr);

    // What is wanted while something else is being asked waits for that, except for quitting,
    // which goes on from there. Wanted again, it shows the question that waits.
    Q_INVOKABLE void closeEntry(qint64 entry);
    Q_INVOKABLE void lockAll();
    Q_INVOKABLE void closeWindow(qint64 window);
    Q_INVOKABLE void quit();

    // From whoever has the entry's tabs.
    Q_INVOKABLE void pagesReady(qint64 entry, const QString &round);
    Q_INVOKABLE void downloadsReady(qint64 entry, const QString &round);
    // The kid stays, or there is something new that nobody has agreed to.
    Q_INVOKABLE void refused(qint64 entry, const QString &round);

    // The answers to unfinished().
    Q_INVOKABLE void closeAnyway();
    Q_INVOKABLE void stay();

    bool isAsking() const { return m_isAsking; }
    // Also while windows that will close wait for their profiles.
    bool isBusy() const { return m_isAsking || !m_leaving.isEmpty(); }
    // Shows the question that waits, if there is one.
    void showQuestion();

    // The kid is in this window now, so it is asked first.
    void noteUsed(WindowId window) { m_used = window; }

signals:
    void pagesRequested(qint64 entry, const QString &round);
    void downloadsRequested(qint64 entry, const QString &round);
    // It isn't closed after all, so what it has agreed to doesn't count any more.
    void resetRequested(qint64 entry);
    // The question that waits is in this entry, perhaps behind another window.
    void questionWanted(qint64 entry);
    // This window waits for a lock that could not be finished. Said once for each try.
    void unfinished(qint64 window);
    void stayed();
    void windowClosed(qint64 window);
    // It isn't busy any more, whatever came out of it.
    void settled();

private:
    struct Wish
    {
        QList<EntryId> entries = {};
        QList<WindowId> windows = {};
        bool allProfiles = false;
        bool allWindows = false;

        bool operator==(const Wish &) const = default;
    };
    struct Leaving
    {
        WindowId window;
        QString round;
        // What has agreed to that. Whatever is opened later has not.
        QSet<EntryId> agreed = {};
    };

    void want(const Wish &wish);
    void begin(const Wish &wish);
    // Everything that would end now. It can be more than when the round began.
    QList<Entry> concerned() const;
    QList<WindowId> windowsToClose() const;
    // The one that is used, and then the newest first.
    QList<WindowId> windowsInOrder() const;
    void nextLater();
    void next();
    void agree(EntryId entry, const QString &round, QSet<EntryId> &agreed);
    void forgetRound();
    void giveUp();
    void commit();
    void leaveWindowsLater();
    void leaveWindows();
    QList<EntryId> openedSinceAgreeing() const;
    void settleLater();
    void noteLocks(const QUuid &profile);
    bool isLeaving(WindowId window) const;
    // Whether this round has asked something there, or is about to.
    bool isAskedIn(WindowId window) const;
    // Also what has agreed in the same round: it closes together or not at all.
    void stayIn(const QList<Leaving> &windows);

    OpenEntries &m_entries;
    ProfileHolders &m_holders;
    ProfileSessions &m_sessions;

    WindowId m_used = 0;
    bool m_isAsking = false;
    Wish m_wish;
    QList<Wish> m_waiting;
    quint64 m_rounds = 0;
    QString m_round;
    EntryId m_asked = 0;
    QSet<EntryId> m_pages;
    QSet<EntryId> m_downloads;
    bool m_nextQueued = false;

    // Windows that wait for the locks.
    QList<Leaving> m_leaving;
    QSet<QUuid> m_saidFailed;
};

} // namespace wakaba
