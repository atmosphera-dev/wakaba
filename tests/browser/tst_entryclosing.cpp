// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "entryclosing.h"

#include "fakeprogram.h"

#include <QSignalSpy>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;
using LockReason = ProfileSession::LockReason;
using State = ProfileSession::State;

namespace {

// Two windows and two profiles. Entries agree at once, unless they are told to wait.
struct Setup
{
    Setup()
    {
        const auto answer = [this](const char *what, auto agree) {
            return [this, what, agree](qint64 entry, const QString &round) {
                asked << QString::fromLatin1(what) + QString::number(entry);
                rounds << round;
                if (!waiting.contains(entry))
                    (closing.*agree)(entry, round);
            };
        };
        QObject::connect(&closing, &EntryClosing::pagesRequested,
                         answer("page ", &EntryClosing::pagesReady));
        QObject::connect(&closing, &EntryClosing::downloadsRequested,
                         answer("download ", &EntryClosing::downloadsReady));
        // As the program does it: the window is hidden and deleted.
        QObject::connect(&closing, &EntryClosing::windowClosed, [this](qint64 window) {
            closed << window;
            openWhenClosed << int(p.holders.unheld().size());
            if (first && window == first->window())
                first.reset();
            else if (second && window == second->window())
                second.reset();
        });
    }

    bool openInBoth(const QUuid &id)
    {
        if (!p.unlock(*first, id))
            return false;
        second->select(EntryKind::Profile, id);
        return second->selectedEntry() != 0;
    }
    EntryId entryOf(const WindowEntries &window, const QUuid &id) const
    {
        for (const Entry &entry : p.entries.ofProfile(id)) {
            if (entry.window == window.window())
                return entry.id;
        }
        return 0;
    }

    FakeProgram p;
    const QUuid home = p.add(u"home"_s);
    const QUuid school = p.add(u"school"_s);
    std::unique_ptr<WindowEntries> first = std::make_unique<WindowEntries>(p.entries);
    std::unique_ptr<WindowEntries> second = std::make_unique<WindowEntries>(p.entries);
    EntryClosing closing{p.entries, p.holders, p.sessions};
    QSet<EntryId> waiting;
    QStringList asked;
    QStringList rounds;
    QList<WindowId> closed;
    QList<int> openWhenClosed;
};

} // namespace

class TestEntryClosing : public QObject
{
    Q_OBJECT

private slots:
    // Line 3.
    void closingAProfile_data()
    {
        QTest::addColumn<bool>("elsewhere");
        QTest::newRow("open only here") << false;
        QTest::newRow("open in another window") << true;
    }

    void closingAProfile()
    {
        QFETCH(bool, elsewhere);
        Setup s;
        QVERIFY(s.p.unlock(*s.first, s.home));
        if (elsewhere)
            s.second->selectAs(*s.first);
        const EntryId entry = s.first->selectedEntry();
        s.closing.closeEntry(entry);
        QTRY_VERIFY(!s.p.entries.entry(entry));
        // Only this window's tabs are asked, pages first.
        QCOMPARE(s.asked, QStringList({u"page %1"_s.arg(entry), u"download %1"_s.arg(entry)}));
        QCOMPARE(s.first->kind(), WindowEntries::NoProfile);
        QCOMPARE(s.first->rowCount(), 1);
        if (elsewhere) {
            QTest::qWait(20);
            QVERIFY(s.p.isUnlocked(s.home));
            QVERIFY(s.second->selectedEntry());
        } else {
            QVERIFY(s.p.becomesLocked(s.home));
            QCOMPARE(s.p.sessions.session(s.home)->lockReason(), LockReason::Kid);
        }
        QVERIFY(s.closed.isEmpty());
    }

    // Line 4.
    void closingGuest()
    {
        Setup s;
        s.first->selectGuest();
        s.second->selectGuest();
        const EntryId entry = s.first->selectedEntry();
        s.closing.closeEntry(entry);
        QTRY_VERIFY(!s.p.entries.entry(entry));
        QCOMPARE(s.first->kind(), WindowEntries::NoProfile);
        QVERIFY(s.second->selectedEntry());
        // No profile is always there.
        s.asked.clear();
        s.closing.closeEntry(s.first->selectedEntry());
        QTest::qWait(20);
        QVERIFY(s.asked.isEmpty());
        QVERIFY(!s.closing.isAsking());
    }

    // Line 5.
    void closingAWindow()
    {
        Setup s;
        QVERIFY(s.openInBoth(s.home));
        QVERIFY(s.p.unlock(*s.first, s.school));
        s.first->selectGuest();
        const WindowId window = s.first->window();
        s.closing.closeWindow(window);
        QTRY_COMPARE(s.closed, QList<WindowId>{window});
        // All four entries there, and none of the other window.
        QCOMPARE(s.asked.size(), 8);
        QCOMPARE(s.openWhenClosed, QList<int>{0});
        QCOMPARE(s.p.state(s.school), State::Locked);
        QCOMPARE(s.p.sessions.session(s.school)->lockReason(), LockReason::Closing);
        QVERIFY(s.p.isUnlocked(s.home));
        QVERIFY(s.second->selectedEntry());
        QCOMPARE(s.second->rowCount(), 2);
    }

    // Line 6.
    void quitting()
    {
        Setup s;
        QVERIFY(s.openInBoth(s.home));
        QVERIFY(s.p.unlock(*s.second, s.school));
        s.closing.quit();
        QTRY_COMPARE(s.closed.size(), 2);
        QCOMPARE(s.openWhenClosed, QList<int>({0, 0}));
        QVERIFY(s.p.sessions.allLocked());
        // All pages in all windows, before any download.
        QCOMPARE(s.asked.size(), 10);
        for (int i = 0; i < 10; ++i)
            QCOMPARE(s.asked.at(i).startsWith(u"page"), i < 5);
        QCOMPARE(QSet<QString>(s.rounds.begin(), s.rounds.end()).size(), 1);
    }

    // Line 7. Guest isn't touched, and each window says why.
    void lockingAll()
    {
        Setup s;
        QVERIFY(s.openInBoth(s.home));
        QVERIFY(s.p.unlock(*s.second, s.school));
        s.first->selectGuest();
        const EntryId guest = s.first->selectedEntry();
        // Nothing is locked while anything of a profile is still open somewhere.
        QList<bool> held;
        connect(&s.p.sessions, &ProfileSessions::sessionChanged, this, [&](const QUuid &) {
            held << (s.p.entries.isHeld(s.home) || s.p.entries.isHeld(s.school));
        });
        s.closing.lockAll();
        QTRY_VERIFY(s.p.sessions.allLocked());
        QVERIFY(!held.isEmpty() && !held.contains(true));
        QCOMPARE(s.asked.size(), 6);
        QCOMPARE(s.first->selectedEntry(), guest);
        QCOMPARE(s.second->profileId(), idToText(s.school));
        QCOMPARE(s.second->selectedEntry(), 0);
        QCOMPARE(s.p.sessions.session(s.home)->lockReason(), LockReason::Kid);
        QVERIFY(s.closed.isEmpty());
    }

    void lockingAllStopsUnlocking()
    {
        Setup s;
        s.p.backend.delay = 20;
        s.first->select(EntryKind::Profile, s.home);
        QVERIFY(s.p.startUnlocking(*s.first, s.home));
        s.closing.lockAll();
        QVERIFY(s.p.becomesLocked(s.home));
        QTest::qWait(40);
        QCOMPARE(s.p.state(s.home), State::Locked);
        QCOMPARE(s.first->selectedEntry(), 0);
    }

    // "Stay here" at any of the two questions, wherever the closing began.
    void staying_data()
    {
        QTest::addColumn<QString>("what");
        QTest::addColumn<bool>("atDownloads");
        for (const char *what : {"entry", "window", "all profiles", "program"}) {
            QTest::addRow("%s, page", what) << QString::fromLatin1(what) << false;
            QTest::addRow("%s, download", what) << QString::fromLatin1(what) << true;
        }
    }

    void staying()
    {
        QFETCH(QString, what);
        QFETCH(bool, atDownloads);
        Setup s;
        QVERIFY(s.openInBoth(s.home));
        QVERIFY(s.p.unlock(*s.first, s.school));
        const EntryId staying = s.first->selectedEntry();
        QSignalSpy stayed(&s.closing, &EntryClosing::stayed);
        QSignalSpy reset(&s.closing, &EntryClosing::resetRequested);
        s.waiting = {staying};
        if (what == u"entry")
            s.closing.closeEntry(staying);
        else if (what == u"window")
            s.closing.closeWindow(s.first->window());
        else if (what == u"all profiles")
            s.closing.lockAll();
        else
            s.closing.quit();
        QTRY_VERIFY(!s.asked.isEmpty() && s.asked.last() == u"page %1"_s.arg(staying));
        const QString round = s.rounds.last();
        if (atDownloads) {
            s.closing.pagesReady(staying, round);
            QTRY_COMPARE(s.asked.last(), u"download %1"_s.arg(staying));
        }
        s.closing.refused(staying, round);
        QCOMPARE(stayed.size(), 1);
        QVERIFY(!s.closing.isAsking());
        // Everyone who was asked, or would have been, starts afresh.
        QCOMPARE(reset.size(),
                 what == u"entry"                  ? 1
                         : what == u"window"       ? 3
                         : what == u"all profiles" ? 3
                                                   : 5);
        QTest::qWait(20);
        QVERIFY(s.closed.isEmpty());
        QVERIFY(s.p.isUnlocked(s.home) && s.p.isUnlocked(s.school));
        QCOMPARE(s.first->selectedEntry(), staying);
        QCOMPARE(s.p.entries.ofProfile(s.home).size(), 2);

        // Late answers of that round do nothing, and the next one asks all again.
        s.asked.clear();
        s.closing.pagesReady(staying, round);
        s.closing.downloadsReady(staying, round);
        s.closing.refused(staying, round);
        QCOMPARE(stayed.size(), 1);
        s.waiting.clear();
        s.closing.quit();
        QTRY_COMPARE(s.closed.size(), 2);
        QCOMPARE(s.asked.size(), 10);
    }

    // The kid is in one of them, and sees its question first. Then the newest one.
    void usedWindowIsAskedFirst()
    {
        Setup s;
        WindowEntries third(s.p.entries);
        const auto pagesOf = [&](std::initializer_list<const WindowEntries *> windows) {
            QStringList pages;
            for (const WindowEntries *window : windows)
                pages << u"page %1"_s.arg(window->selectedEntry());
            return pages;
        };
        const QStringList newest = pagesOf({&third, s.second.get(), s.first.get()});
        const QStringList used = pagesOf({s.second.get(), &third, s.first.get()});
        s.closing.quit();
        QTRY_VERIFY(s.asked.size() >= 3);
        QCOMPARE(s.asked.first(3), newest);
        s.closing.stay();

        Setup other;
        WindowEntries last(other.p.entries);
        other.closing.noteUsed(other.second->window());
        other.closing.quit();
        QTRY_VERIFY(other.asked.size() >= 3);
        QCOMPARE(other.asked.first(3), used);
    }

    // The trap of two windows with one profile.
    void noWindowAgreesForAnother()
    {
        Setup s;
        QVERIFY(s.openInBoth(s.home));
        const EntryId mine = s.entryOf(*s.first, s.home);
        const EntryId other = s.entryOf(*s.second, s.home);
        s.waiting = {mine};
        s.closing.noteUsed(s.first->window());
        s.closing.lockAll();
        QTRY_VERIFY(!s.asked.isEmpty());
        const QString round = s.rounds.last();
        s.closing.pagesReady(other, round);
        s.closing.downloadsReady(other, round);
        // Not at this question, and not in this round.
        s.closing.downloadsReady(mine, round);
        s.closing.pagesReady(mine, u"another"_s);
        s.closing.refused(other, u"another"_s);
        QTest::qWait(20);
        QCOMPARE(s.asked, QStringList{u"page %1"_s.arg(mine)});
        QVERIFY(s.p.isUnlocked(s.home));
        s.waiting.clear();
        s.closing.pagesReady(mine, round);
        QVERIFY(s.p.becomesLocked(s.home));
        QCOMPARE(s.asked.size(), 4);
    }

    // Something new that nobody has agreed to.
    void agreementIsTakenBack()
    {
        Setup s;
        QVERIFY(s.p.unlock(*s.first, s.home));
        QVERIFY(s.p.unlock(*s.first, s.school));
        const EntryId home = s.entryOf(*s.first, s.home);
        s.waiting = {s.entryOf(*s.first, s.school)};
        QSignalSpy stayed(&s.closing, &EntryClosing::stayed);
        s.closing.closeWindow(s.first->window());
        QTRY_VERIFY(!s.asked.isEmpty()
                    && s.asked.last().endsWith(QString::number(s.entryOf(*s.first, s.school))));
        s.closing.refused(home, s.rounds.last());
        QCOMPARE(stayed.size(), 1);
        QVERIFY(!s.closing.isAsking());
    }

    // Also while the window waits for a lock. What agreed with it stays, too.
    void agreementIsTakenBackWhileLocking()
    {
        Setup s;
        s.p.backend.delay = 200;
        QVERIFY(s.p.unlock(*s.first, s.home));
        s.closing.quit();
        QTRY_COMPARE(s.p.state(s.home), State::Locking);
        QVERIFY(s.first && s.second);
        s.closing.refused(s.p.entries.inWindow(s.second->window()).first().id, s.rounds.last());
        QVERIFY(s.p.becomesLocked(s.home));
        QTest::qWait(50);
        QVERIFY(s.closed.isEmpty());
        // Both can be closed as before.
        s.closing.closeWindow(s.first->window());
        QTRY_COMPARE(s.closed.size(), 1);
    }

    // Nothing may stay unlocked behind a closed window, and nothing goes without being asked.
    void placeOpenedWhileAskingIsAskedToo()
    {
        Setup s;
        s.p.backend.delay = 1;
        QVERIFY(s.p.unlock(*s.first, s.home));
        const EntryId home = s.first->selectedEntry();
        s.waiting = {home};
        s.closing.closeWindow(s.first->window());
        QTRY_VERIFY(!s.asked.isEmpty() && s.asked.last() == u"page %1"_s.arg(home));
        s.closing.pagesReady(home, s.rounds.last());
        QTRY_COMPARE(s.asked.last(), u"download %1"_s.arg(home));
        QVERIFY(s.p.unlock(*s.first, s.school));
        const EntryId school = s.first->selectedEntry();
        s.closing.downloadsReady(home, s.rounds.last());
        QTRY_COMPARE(s.closed.size(), 1);
        QVERIFY(s.asked.contains(u"page %1"_s.arg(school)));
        QVERIFY(s.asked.contains(u"download %1"_s.arg(school)));
        QVERIFY(s.p.sessions.allLocked());
    }

    // Guest can be chosen in a window that has agreed to close and waits for a lock.
    void placeOpenedWhileLockingIsAskedToo_data()
    {
        QTest::addColumn<bool>("agrees");
        QTest::newRow("agrees") << true;
        QTest::newRow("stays") << false;
    }

    void placeOpenedWhileLockingIsAskedToo()
    {
        QFETCH(bool, agrees);
        Setup s;
        s.p.backend.delay = 200;
        QVERIFY(s.p.unlock(*s.first, s.home));
        const WindowId window = s.first->window();
        s.closing.closeWindow(window);
        QTRY_COMPARE(s.p.state(s.home), State::Locking);
        s.first->selectGuest();
        const EntryId guest = s.first->selectedEntry();
        QVERIFY(guest);
        s.waiting = {guest};
        s.asked.clear();
        QVERIFY(s.p.becomesLocked(s.home));
        QTRY_COMPARE(s.asked, QStringList{u"page %1"_s.arg(guest)});
        QTest::qWait(50);
        QVERIFY(s.closed.isEmpty());
        QVERIFY(s.closing.isAsking());
        if (agrees) {
            s.closing.pagesReady(guest, s.rounds.last());
            QTRY_COMPARE(s.asked.last(), u"download %1"_s.arg(guest));
            QVERIFY(s.closed.isEmpty());
            s.closing.downloadsReady(guest, s.rounds.last());
            QTRY_COMPARE(s.closed, QList<WindowId>{window});
            // Nobody was asked twice.
            QCOMPARE(s.asked.size(), 2);
            return;
        }
        QSignalSpy stayed(&s.closing, &EntryClosing::stayed);
        s.closing.refused(guest, s.rounds.last());
        QCOMPARE(stayed.size(), 1);
        QTest::qWait(50);
        QVERIFY(s.closed.isEmpty());
        QVERIFY(!s.closing.isBusy());
        QCOMPARE(s.first->selectedEntry(), guest);
        // The next time it is asked again.
        s.waiting.clear();
        s.closing.closeWindow(window);
        QTRY_COMPARE(s.closed, QList<WindowId>{window});
    }

    void profileUnlockedWhileTheWindowWaitsIsLockedToo()
    {
        Setup s;
        s.p.backend.delay = 200;
        QVERIFY(s.p.unlock(*s.first, s.home));
        s.closing.closeWindow(s.first->window());
        QTRY_COMPARE(s.p.state(s.home), State::Locking);
        QVERIFY(s.p.startUnlocking(*s.first, s.school));
        QTRY_COMPARE(s.closed.size(), 1);
        QVERIFY(s.p.becomesLocked(s.school));
        QVERIFY(s.p.becomesLocked(s.home));
    }

    // Line 8 while a question is open: it has nothing to ask about any more.
    void lockedWhileAsked()
    {
        Setup s;
        QVERIFY(s.p.unlock(*s.first, s.home));
        s.waiting = {s.first->selectedEntry()};
        s.closing.closeWindow(s.first->window());
        QTRY_VERIFY(!s.asked.isEmpty()
                    && s.asked.last().endsWith(QString::number(*s.waiting.begin())));
        s.p.sessions.backendLocked(s.home, LockReason::Sleep);
        QTRY_COMPARE(s.closed.size(), 1);
        QCOMPARE(s.p.sessions.session(s.home)->lockReason(), LockReason::Sleep);
    }

    void secondWishWaits()
    {
        Setup s;
        QVERIFY(s.openInBoth(s.home));
        const EntryId mine = s.entryOf(*s.first, s.home);
        const EntryId other = s.entryOf(*s.second, s.home);
        s.waiting = {mine};
        QSignalSpy wanted(&s.closing, &EntryClosing::questionWanted);
        s.closing.closeEntry(mine);
        QTRY_COMPARE(s.asked.size(), 1);
        s.closing.closeEntry(other);
        s.closing.closeEntry(other);
        // The question that waits is shown instead.
        QCOMPARE(wanted.size(), 2);
        QCOMPARE(wanted.last().first().toLongLong(), mine);
        s.waiting.clear();
        s.closing.pagesReady(mine, s.rounds.last());
        QTRY_VERIFY(!s.p.entries.isHeld(s.home));
        QVERIFY(s.p.becomesLocked(s.home));
        QCOMPARE(s.asked.size(), 4);
        QVERIFY(s.rounds.first() != s.rounds.last());
    }

    void quittingGoesOnFromAQuestion()
    {
        Setup s;
        QVERIFY(s.openInBoth(s.home));
        const EntryId mine = s.entryOf(*s.first, s.home);
        s.waiting = {mine};
        s.closing.closeEntry(mine);
        QTRY_COMPARE(s.asked.size(), 1);
        s.closing.quit();
        s.closing.quit();
        QCOMPARE(s.asked.size(), 1);
        s.waiting.clear();
        s.closing.pagesReady(mine, s.rounds.last());
        QTRY_COMPARE(s.closed.size(), 2);
        QCOMPARE(s.asked.count(u"page %1"_s.arg(mine)), 1);
        QVERIFY(s.p.sessions.allLocked());
    }

    // One of the windows is leaving already, and Guest was opened in it since.
    void quittingAsksWhatWasOpenedMeanwhile_data()
    {
        QTest::addColumn<bool>("isAskedAlready");
        QTest::addColumn<bool>("agrees");
        QTest::newRow("before the question, agrees") << false << true;
        QTest::newRow("before the question, stays") << false << false;
        QTest::newRow("at the question, agrees") << true << true;
        QTest::newRow("at the question, stays") << true << false;
    }

    void quittingAsksWhatWasOpenedMeanwhile()
    {
        QFETCH(bool, isAskedAlready);
        QFETCH(bool, agrees);
        Setup s;
        s.p.backend.delay = 200;
        QVERIFY(s.p.unlock(*s.first, s.home));
        s.closing.closeWindow(s.first->window());
        QTRY_COMPARE(s.p.state(s.home), State::Locking);
        s.first->selectGuest();
        const EntryId guest = s.first->selectedEntry();
        const QString question = u"page %1"_s.arg(guest);
        s.waiting = {guest};
        if (isAskedAlready)
            QTRY_VERIFY(s.asked.contains(question));
        s.closing.quit();
        QTRY_VERIFY(s.asked.contains(question));
        QVERIFY(s.p.becomesLocked(s.home));
        QSignalSpy stayed(&s.closing, &EntryClosing::stayed);
        s.waiting.clear();
        if (agrees)
            s.closing.pagesReady(guest, s.rounds.last());
        else
            s.closing.refused(guest, s.rounds.last());
        if (agrees) {
            QTRY_COMPARE(s.closed.size(), 2);
        } else {
            QTest::qWait(50);
            QCOMPARE(stayed.size(), 1);
            QCOMPARE(s.closed, QList<WindowId>());
            QCOMPARE(s.first->selectedEntry(), guest);
        }
        QVERIFY(!s.closing.isBusy());
        QCOMPARE(s.asked.count(question), 1);
    }

    // In a window that is leaving, while Guest, opened there since, is asked. Its question goes
    // with that, so nothing may wait for the answer.
    void olderAgreementIsTakenBack_data()
    {
        QTest::addColumn<bool>("quitting");
        QTest::addColumn<bool>("byTheKid");
        QTest::newRow("window") << false << false;
        QTest::newRow("window, the kid stays") << false << true;
        QTest::newRow("program") << true << false;
        QTest::newRow("program, the kid stays") << true << true;
    }

    void olderAgreementIsTakenBack()
    {
        QFETCH(bool, quitting);
        QFETCH(bool, byTheKid);
        Setup s;
        s.p.backend.delay = 200;
        QVERIFY(s.p.unlock(*s.first, s.home));
        s.closing.closeWindow(s.first->window());
        QTRY_COMPARE(s.p.state(s.home), State::Locking);
        const EntryId agreed = s.p.entries.inWindow(s.first->window()).first().id;
        const QString round = s.rounds.last();
        s.first->selectGuest();
        const EntryId guest = s.first->selectedEntry();
        QVERIFY(guest != agreed);
        s.waiting = {guest};
        QTRY_COMPARE(s.asked.last(), u"page %1"_s.arg(guest));
        if (quitting)
            s.closing.quit();
        QSignalSpy stayed(&s.closing, &EntryClosing::stayed);
        QSignalSpy settled(&s.closing, &EntryClosing::settled);
        if (byTheKid)
            s.closing.stay();
        else
            s.closing.refused(agreed, round);
        QCOMPARE(stayed.size(), 1);
        QVERIFY(!s.closing.isBusy());
        QTRY_VERIFY(!settled.isEmpty());
        QTest::qWait(50);
        QCOMPARE(s.closed, QList<WindowId>());
        QCOMPARE(s.first->selectedEntry(), guest);
        // The next time all are asked again.
        s.waiting.clear();
        s.asked.clear();
        s.closing.quit();
        QTRY_COMPARE(s.closed.size(), 2);
        QVERIFY(s.asked.contains(u"page %1"_s.arg(agreed)));
        QVERIFY(s.asked.contains(u"page %1"_s.arg(guest)));
    }

    // Something else that is asked meanwhile goes on.
    void takingBackLeavesOtherWindowsAlone()
    {
        Setup s;
        s.p.backend.delay = 200;
        QVERIFY(s.p.unlock(*s.first, s.home));
        s.closing.closeWindow(s.first->window());
        QTRY_COMPARE(s.p.state(s.home), State::Locking);
        const QString round = s.rounds.last();
        s.second->selectGuest();
        const EntryId other = s.second->selectedEntry();
        s.waiting = {other};
        s.closing.closeEntry(other);
        QTRY_COMPARE(s.asked.last(), u"page %1"_s.arg(other));
        s.closing.refused(s.p.entries.inWindow(s.first->window()).first().id, round);
        QVERIFY(s.closing.isAsking());
        s.waiting.clear();
        s.closing.pagesReady(other, s.rounds.last());
        QTRY_VERIFY(!s.p.entries.entry(other));
        QVERIFY(s.closed.isEmpty());
    }

    // The window waits, says so once for each try, and the kid decides.
    void unfinishedLock_data()
    {
        QTest::addColumn<bool>("anyway");
        QTest::newRow("close anyway") << true;
        QTest::newRow("stay") << false;
    }

    void unfinishedLock()
    {
        QFETCH(bool, anyway);
        Setup s;
        QVERIFY(s.p.unlock(*s.first, s.home));
        QVERIFY(s.p.unlock(*s.first, s.school));
        s.p.backend.failsToLock = true;
        const WindowId window = s.first->window();
        QSignalSpy unfinished(&s.closing, &EntryClosing::unfinished);
        s.closing.closeWindow(window);
        QTRY_COMPARE(s.p.sessions.session(s.home)->lockProgress(),
                     ProfileSession::LockProgress::Failed);
        QTRY_COMPARE(s.p.sessions.session(s.school)->lockProgress(),
                     ProfileSession::LockProgress::Failed);
        QCOMPARE(unfinished.size(), 2);
        // Looking at it again says nothing new.
        emit s.p.sessions.sessionChanged(s.home);
        QCOMPARE(unfinished.size(), 2);
        QTest::qWait(20);
        QVERIFY(s.closed.isEmpty());
        // Asked for again by the kid, it is.
        s.closing.closeWindow(window);
        QCOMPARE(unfinished.size(), 3);
        if (anyway) {
            s.closing.closeAnyway();
            QCOMPARE(s.closed, QList<WindowId>{window});
            QVERIFY(s.p.state(s.home) != State::Unlocked);
            return;
        }
        s.closing.stay();
        s.p.backend.failsToLock = false;
        QTest::qWait(20);
        QVERIFY(s.closed.isEmpty());
        // The next time tries it again.
        s.closing.closeWindow(window);
        QTRY_COMPARE(s.closed, QList<WindowId>{window});
        QVERIFY(s.p.sessions.allLocked());
        QCOMPARE(unfinished.size(), 3);
    }

    // It finishes after all, while the kid still looks at the question.
    void lateLockLetsTheWindowGo()
    {
        Setup s;
        QVERIFY(s.p.unlock(*s.first, s.home));
        s.p.backend.failsToLock = true;
        s.closing.closeWindow(s.first->window());
        QTRY_COMPARE(s.p.sessions.session(s.home)->lockProgress(),
                     ProfileSession::LockProgress::Failed);
        s.p.backend.failsToLock = false;
        s.p.sessions.backendLocked(s.home, LockReason::None);
        QTRY_COMPARE(s.closed.size(), 1);
        QCOMPARE(s.p.state(s.home), State::Locked);
    }

    // Whoever wants to open something waits for that.
    void settles_data()
    {
        QTest::addColumn<bool>("closes");
        QTest::newRow("closed") << true;
        QTest::newRow("stayed") << false;
    }

    void settles()
    {
        QFETCH(bool, closes);
        Setup s;
        QVERIFY(s.p.unlock(*s.first, s.home));
        QSignalSpy settled(&s.closing, &EntryClosing::settled);
        connect(&s.closing, &EntryClosing::settled, this, [&s] { QVERIFY(!s.closing.isBusy()); });
        QSignalSpy wanted(&s.closing, &EntryClosing::questionWanted);
        const EntryId entry = s.first->selectedEntry();
        s.waiting = {entry};
        QVERIFY(!s.closing.isBusy());
        s.closing.showQuestion();
        QCOMPARE(wanted.size(), 0);
        s.closing.closeWindow(s.first->window());
        QVERIFY(s.closing.isBusy());
        const QString asked = u"page %1"_s.arg(entry);
        QTRY_VERIFY(!s.asked.isEmpty() && s.asked.last() == asked);
        s.closing.showQuestion();
        QCOMPARE(wanted.size(), 1);
        QTest::qWait(20);
        QCOMPARE(settled.size(), 0);
        if (closes) {
            s.closing.pagesReady(entry, s.rounds.last());
            s.waiting.clear();
            QTRY_VERIFY(s.asked.last().startsWith(u"download"));
            // Until the profile is locked and the window is gone.
            QTRY_VERIFY(!settled.isEmpty());
            QCOMPARE(s.closed.size(), 1);
        } else {
            s.closing.refused(entry, s.rounds.last());
            QTRY_VERIFY(!settled.isEmpty());
            QVERIFY(s.closed.isEmpty());
        }
        QVERIFY(!s.closing.isBusy());
    }

    void windowThatIsGoneIsNotWaitedFor()
    {
        Setup s;
        QVERIFY(s.openInBoth(s.home));
        s.waiting = {s.entryOf(*s.first, s.home)};
        s.closing.quit();
        QTRY_VERIFY(!s.asked.isEmpty()
                    && s.asked.last().endsWith(QString::number(*s.waiting.begin())));
        s.first.reset();
        QTRY_COMPARE(s.closed.size(), 1);
        QVERIFY(!s.second);
        QVERIFY(s.p.sessions.allLocked());
    }
};

QTEST_MAIN(TestEntryClosing)
#include "tst_entryclosing.moc"
