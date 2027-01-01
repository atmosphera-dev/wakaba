// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profileholders.h"

#include "fakeprogram.h"
#include "profilesettingseditor.h"
#include "siterecordsmodel.h"

#include <QSignalSpy>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;
using LockReason = ProfileSession::LockReason;
using State = ProfileSession::State;

class TestProfileHolders : public QObject
{
    Q_OBJECT

private slots:
    // Line 3: only the last window that lets go of it locks a profile.
    void lastWindowLocks()
    {
        FakeProgram p;
        const QUuid home = p.add(u"home"_s);
        WindowEntries first(p.entries);
        WindowEntries second(p.entries);
        QVERIFY(p.unlock(first, home));
        second.selectAs(first);
        QVERIFY(second.selectedEntry());

        p.entries.end({first.selectedEntry()}, OpenEntries::End::Closed);
        QVERIFY(p.holders.unheld().isEmpty());
        QTest::qWait(20);
        QVERIFY(p.isUnlocked(home));

        p.entries.end({second.selectedEntry()}, OpenEntries::End::Closed);
        QCOMPARE(p.holders.unheld(), QList<QUuid>{home});
        p.holders.lockUnheld(LockReason::Kid);
        QCOMPARE(p.state(home), State::Locking);
        QCOMPARE(p.holders.unheld(), QList<QUuid>{home});
        QVERIFY(p.becomesLocked(home));
        QCOMPARE(p.sessions.session(home)->lockReason(), LockReason::Kid);
        QVERIFY(p.holders.unheld().isEmpty());
    }

    // The same when nobody thinks of it: the window is just gone.
    void lostWindowLocksToo()
    {
        FakeProgram p;
        const QUuid home = p.add(u"home"_s);
        const QUuid school = p.add(u"school"_s);
        WindowEntries other(p.entries);
        auto window = std::make_unique<WindowEntries>(p.entries);
        QVERIFY(p.unlock(*window, home));
        QVERIFY(p.unlock(*window, school));
        QVERIFY(p.unlock(other, home) || other.selectedEntry());
        window.reset();
        QVERIFY(p.becomesLocked(school));
        QVERIFY(p.isUnlocked(home));
    }

    // Line 1: switching to something else is not letting go.
    void selectingSomethingElseKeepsItOpen()
    {
        FakeProgram p;
        const QUuid home = p.add(u"home"_s);
        WindowEntries window(p.entries);
        QVERIFY(p.unlock(window, home));
        window.selectGuest();
        QTest::qWait(20);
        QVERIFY(p.isUnlocked(home));
        QVERIFY(p.entries.isHeld(home));
    }

    // Line 8.
    void lockedByItselfEndsInAllWindows()
    {
        FakeProgram p;
        const QUuid home = p.add(u"home"_s);
        WindowEntries first(p.entries);
        WindowEntries second(p.entries);
        QVERIFY(p.unlock(first, home));
        second.selectAs(first);
        // Nothing of it is shown any more when the backend is asked to lock.
        bool wasHeld = true;
        connect(&p.sessions, &ProfileSessions::sessionChanged, this,
                [&](const QUuid &id) { wasHeld = p.entries.isHeld(id); });
        p.sessions.backendLocked(home, LockReason::Idle);
        QVERIFY(!wasHeld);
        QCOMPARE(first.selectedEntry(), 0);
        QCOMPARE(second.selectedEntry(), 0);
        QCOMPARE(first.profileId(), idToText(home));
        QVERIFY(p.becomesLocked(home));
        QCOMPARE(p.sessions.session(home)->lockReason(), LockReason::Idle);
    }

    // Two windows, tabs and a waiting link: nothing of it is left anywhere.
    void deletedProfileIsNowhere()
    {
        FakeProgram p;
        const QUuid home = p.add(u"home"_s);
        const QUuid school = p.add(u"school"_s);
        WindowEntries first(p.entries);
        WindowEntries second(p.entries);
        WindowEntries third(p.entries);
        QVERIFY(p.unlock(first, home));
        second.selectAs(first);
        third.select(EntryKind::Profile, school);
        third.addLink(QUrl(u"https://a.example/"_s));
        third.show({EntryKind::Profile, home});
        QCOMPARE(p.sessions.remove(home, u"home"_s), ProfileSessions::RemoveResult::Removed);
        // The lock lets go of it first, everywhere.
        QVERIFY(!p.entries.isHeld(home));
        QTRY_VERIFY(!p.registry.profile(home));
        QVERIFY(!QDir(p.registry.folderOf(home)).exists());
        for (const WindowEntries *window : {&first, &second, &third}) {
            QCOMPARE(window->kind(), WindowEntries::NoProfile);
            QVERIFY(window->selectedEntry());
        }
        // That was not the kid's choice.
        third.show({EntryKind::Profile, school});
        QVERIFY(third.isLinkWaiting());

        QCOMPARE(p.sessions.remove(school, u"school"_s), ProfileSessions::RemoveResult::Removed);
        QTRY_VERIFY(!p.registry.profile(school));
        third.show({EntryKind::Profile, school});
        QVERIFY(!third.isLinkWaiting());
    }

    void profileThatCannotBeDeletedStaysSelected()
    {
        FakeProgram p;
        const QUuid home = p.add(u"home"_s);
        WindowEntries window(p.entries);
        QVERIFY(p.unlock(window, home));
        p.backend.failsToRemove = true;
        QSignalSpy finished(&p.sessions, &ProfileSessions::removeFinished);
        QCOMPARE(p.sessions.remove(home, u"home"_s), ProfileSessions::RemoveResult::Removed);
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(window.profileId(), idToText(home));
        QVERIFY(p.registry.profile(home)->halfDeleted);
        p.backend.failsToRemove = false;
        QCOMPARE(p.sessions.remove(home, u"home"_s), ProfileSessions::RemoveResult::Removed);
        QTRY_COMPARE(window.kind(), WindowEntries::NoProfile);
    }

    void saysWhatIsBeingSavedInAllWindows()
    {
        FakeProgram p;
        const QUuid home = p.add(u"home"_s);
        WindowEntries first(p.entries);
        WindowEntries second(p.entries);
        QVERIFY(p.unlock(first, home));
        second.selectAs(first);
        QTemporaryDir folder;
        const auto listFor = [&](const WindowEntries &window, const QString &name) {
            auto list = std::make_unique<DownloadList>(QStringList{folder.path()});
            p.holders.watchDownloads(window.selectedEntry(), list.get());
            const auto id = list->add({.fileName = name,
                                       .size = 10,
                                       .save = [](const QString &in, const QString &safe)
                                               -> std::variant<QString, SaveProblem> {
                                           return QString(in + u'/' + safe);
                                       },
                                       .cancel = [] {},
                                       .source = {}});
            list->save(id, name, 0);
            return list;
        };
        QSignalSpy changed(&p.holders, &ProfileHolders::savingChanged);
        const auto one = listFor(first, u"a.pdf"_s);
        const auto two = listFor(second, u"b.pdf"_s);
        QCOMPARE(p.holders.savingIn(idToText(home)), QStringList({u"a.pdf"_s, u"b.pdf"_s}));
        QCOMPARE(changed.size(), 2);
        QVERIFY(p.holders.savingIn({}).isEmpty());
        p.entries.end({second.selectedEntry()}, OpenEntries::End::Closed);
        QCOMPARE(p.holders.savingIn(idToText(home)), QStringList(u"a.pdf"_s));
        QCOMPARE(changed.size(), 3);
    }

    void unlockedProfileOpensWhereItWasUnlocked()
    {
        FakeProgram p;
        p.backend.delay = 20;
        const QUuid home = p.add(u"home"_s);
        WindowEntries first(p.entries);
        WindowEntries second(p.entries);
        first.select(EntryKind::Profile, home);
        QVERIFY(p.startUnlocking(first, home));
        // The kid looks at something else meanwhile.
        first.selectGuest();
        QTRY_VERIFY(p.isUnlocked(home));
        QCOMPARE(p.entries.ofProfile(home).size(), 1);
        QCOMPARE(p.entries.ofProfile(home).first().window, first.window());
        QCOMPARE(first.kind(), WindowEntries::Guest);
        QTest::qWait(30);
        QVERIFY(p.isUnlocked(home));
        QCOMPARE(second.rowCount(), 1);
    }

    void unlockingStopsWithItsWindow()
    {
        FakeProgram p;
        p.backend.delay = 20;
        const QUuid home = p.add(u"home"_s);
        WindowEntries other(p.entries);
        auto window = std::make_unique<WindowEntries>(p.entries);
        QVERIFY(p.startUnlocking(*window, home));
        window.reset();
        QCOMPARE(p.holders.unheld(), QList<QUuid>{home});
        QVERIFY(p.becomesLocked(home));
        QVERIFY(!p.entries.isHeld(home));
    }

    // A wrong password leaves nothing behind that would open it another time.
    void refusedPasswordExpectsNothing()
    {
        FakeProgram p;
        const QUuid home = p.add(u"home"_s);
        WindowEntries first(p.entries);
        WindowEntries second(p.entries);
        QVERIFY(p.startUnlocking(first, home, u"wuff"_s));
        QTRY_COMPARE(p.state(home), State::Locked);
        QVERIFY(p.unlock(second, home));
        QCOMPARE(p.entries.ofProfile(home).size(), 1);
        QCOMPARE(first.rowCount(), 1);
    }

    void newProfileWaitsForItsWindow_data()
    {
        QTest::addColumn<bool>("windowGoes");
        QTest::newRow("window stays") << false;
        QTest::newRow("window goes") << true;
    }

    void newProfileWaitsForItsWindow()
    {
        QFETCH(bool, windowGoes);
        FakeProgram p;
        p.backend.delay = 20;
        WindowEntries other(p.entries);
        auto window = std::make_unique<WindowEntries>(p.entries);
        QUuid made;
        connect(&p.sessions, &ProfileSessions::createFinished, this,
                [&](ProfileSessions::CreateResult, const QUuid &id) {
                    made = id;
                    if (window)
                        window->select(EntryKind::Profile, id);
                });
        p.holders.expectNew(window->window());
        QString text = p.password;
        QCOMPARE(p.sessions.create(u"new"_s, {}, Password::take(text)),
                 ProfileSessions::CreateResult::Created);
        if (windowGoes)
            window.reset();
        QTRY_VERIFY(!made.isNull());
        QTest::qWait(60);
        QCOMPARE(p.isUnlocked(made), !windowGoes);
        QCOMPARE(p.entries.isHeld(made), !windowGoes);
    }

    void failedLockIsNotTriedForEver()
    {
        FakeProgram p;
        const QUuid home = p.add(u"home"_s);
        WindowEntries window(p.entries);
        QVERIFY(p.unlock(window, home));
        p.backend.failsToLock = true;
        QSignalSpy progress(p.sessions.session(home), &ProfileSession::lockProgressChanged);
        p.entries.end({window.selectedEntry()}, OpenEntries::End::Closed);
        QTRY_COMPARE(p.sessions.session(home)->lockProgress(),
                     ProfileSession::LockProgress::Failed);
        QTest::qWait(50);
        QCOMPARE(progress.size(), 1);
        QCOMPARE(p.holders.unheld(), QList<QUuid>{home});
        p.backend.failsToLock = false;
        p.holders.lockUnheld(LockReason::Closing);
        QVERIFY(p.becomesLocked(home));
    }

    void settingsAreTheSameInAllWindows()
    {
        FakeProgram p;
        const QUuid home = p.add(u"home"_s);
        WindowEntries first(p.entries);
        WindowEntries second(p.entries);
        QVERIFY(!p.holders.settingsOf(idToText(home)));
        QVERIFY(p.unlock(first, home));
        second.selectAs(first);
        const QPointer<ProfileSettingsEditor> editor = p.holders.settingsOf(idToText(home));
        QVERIFY(editor && editor->available());
        editor->setLockMinutes(30);
        QCOMPARE(p.sessions.lockMinutes(home), 30);
        const QPointer<SiteRecordsModel> firstRecords = p.holders.recordsOf(first.selectedEntry());
        const QPointer<SiteRecordsModel> secondRecords =
                p.holders.recordsOf(second.selectedEntry());
        QVERIFY(firstRecords && secondRecords && firstRecords != secondRecords);

        p.entries.end({first.selectedEntry()}, OpenEntries::End::Closed);
        QCOMPARE(p.holders.settingsOf(idToText(home)), editor.data());
        QVERIFY(editor->available());
        p.entries.end({second.selectedEntry()}, OpenEntries::End::Closed);
        // Whoever still has it can't change anything any more, before it is locked.
        QVERIFY(!p.holders.settingsOf(idToText(home)));
        QVERIFY(!editor || !editor->available());
        QVERIFY(p.becomesLocked(home));
        QTRY_VERIFY(!editor && !firstRecords && !secondRecords);
    }

    // Line 8: only what is selected in a window is used there.
    void useCountsForTheSelectedProfileOnly()
    {
        FakeProgram p;
        const QUuid home = p.add(u"home"_s);
        const QUuid school = p.add(u"school"_s);
        WindowEntries first(p.entries);
        WindowEntries second(p.entries);
        QVERIFY(p.unlock(first, home));
        QVERIFY(p.unlock(second, school));
        QCOMPARE(first.usedContext(), p.entries.ofProfile(home).first().context.data());
        QCOMPARE(second.usedContext(), p.entries.ofProfile(school).first().context.data());
        second.selectAs(first);
        QCOMPARE(second.usedContext(), first.usedContext());
        // Browsing as guest uses no profile.
        first.selectGuest();
        QCOMPARE(first.usedContext(), nullptr);
        first.selectNoProfile();
        QCOMPARE(first.usedContext(), nullptr);
    }
};

QTEST_MAIN(TestProfileHolders)
#include "tst_profileholders.moc"
