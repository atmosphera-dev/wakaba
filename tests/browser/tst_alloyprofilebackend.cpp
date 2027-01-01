// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "alloyprofilebackend.h"
#include "encryptedprofile.h"
#include "fakealloyprofile.h"
#include "idtext.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestAlloyProfileBackend : public QObject
{
    Q_OBJECT

private:
    // A backend with one profile that Alloy knows.
    struct Setup
    {
        AlloyCalls calls()
        {
            AlloyCalls result;
            result.create = [](const QString &, const CefString &) { return nullptr; };
            result.open = [this](const QString &) { return CefRefPtr<AlloyProfile>(alloy); };
            result.makeContext = [](CefRefPtr<AlloyProfile>, AlloyCalls::Sites, AlloyCalls::ContextReady ready) {
                ready(true, nullptr);
            };
            if (canChangePassword)
                result.changePassword = [](CefRefPtr<AlloyProfile>, const CefString &current,
                                           const CefString &) {
                    return current.ToString() == "right" ? PasswordChange::Done
                                                         : PasswordChange::WrongPassword;
                };
            result.flushCookies = [this](CefRefPtr<CefRequestContext>, std::function<void()> done) {
                flushes.push_back(std::move(done));
                return true;
            };
            return result;
        }

        QString folder() const { return directory.filePath(idToText(id)); }

        void unlock(const QString &path)
        {
            QString text = u"right"_s;
            backend.unlock(path, Password::take(text), [this](bool ok) { answers << ok; });
        }

        bool open()
        {
            backend.start();
            unlock(folder());
            return QTest::qWaitFor([&] { return answers == QList<bool>{true}; });
        }

        // Everything that was listed, one item for each answer.
        void list()
        {
            backend.list(id, [this](const auto &records) { listed << records; });
        }
        void forget(bool all)
        {
            const auto answer = [this](bool ok) { forgotten << ok; };
            if (all)
                backend.forgetAll(id, answer);
            else
                backend.forget(id, u"wikipedia.org"_s, answer);
        }

        void changePassword(const QString &path, QString current)
        {
            QString next = u"new"_s;
            backend.changePassword(path, Password::take(current), Password::take(next),
                                   [this](PasswordChange result) { changes << result; });
        }

        bool canChangePassword = true;
        QList<PasswordChange> changes;
        const QUuid id = QUuid::createUuid();
        QTemporaryDir directory;
        CefRefPtr<FakeAlloyProfile> alloy = new FakeAlloyProfile;
        QList<bool> answers;
        QList<std::optional<QList<SiteRecord>>> listed;
        QList<bool> forgotten;
        std::vector<std::function<void()>> flushes;
        AlloyProfileBackend backend{calls(), {}};
    };

private slots:
    void gracefulBackendRetiresContextThenAwaitsFlushAndNativeLock()
    {
        Setup setup;
        QVERIFY(setup.open());
        setup.answers.clear();
        setup.backend.lockGracefully(setup.folder(), [&](bool ok) { setup.answers << ok; });
        QVERIFY(!setup.backend.context(setup.id));
        QCOMPARE(setup.flushes.size(), size_t(1));
        QCOMPARE(setup.alloy->lockTries, 0);
        setup.flushes.front()();
        QCOMPARE(setup.alloy->lockTries, 1);
        QVERIFY(setup.answers.isEmpty());
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(setup.answers, QList<bool>{true});
        setup.backend.lockGracefully(u"not-a-profile-id"_s, [&](bool ok) { setup.answers << ok; });
        QTRY_COMPARE(setup.answers, QList<bool>({true, true}));
        QCOMPARE(setup.alloy->lockTries, 1);
    }

    void waitsForTheEngine()
    {
        Setup setup;
        setup.unlock(setup.folder());
        QTest::qWait(50);
        QCOMPARE(setup.alloy->unlocks.load(), 0);
        QVERIFY(setup.answers.isEmpty());
        setup.backend.start();
        QTRY_COMPARE(setup.answers, QList<bool>{true});
    }

    void changesPasswords()
    {
        Setup setup;
        QVERIFY(setup.backend.canChangePassword());
        QVERIFY(!AlloyProfileBackend().canChangePassword());
        // It waits for the engine, like everything.
        setup.changePassword(setup.folder(), u"right"_s);
        QTest::qWait(30);
        QVERIFY(setup.changes.isEmpty());
        QVERIFY(setup.open());
        // That came first, while it was locked.
        QTRY_COMPARE(setup.changes, QList<PasswordChange>{PasswordChange::Failed});
        setup.changePassword(setup.folder(), u"wrong"_s);
        QTRY_COMPARE(setup.changes.size(), 2);
        QCOMPARE(setup.changes.last(), PasswordChange::WrongPassword);
        setup.changePassword(setup.folder(), u"right"_s);
        QTRY_COMPARE(setup.changes.size(), 3);
        QCOMPARE(setup.changes.last(), PasswordChange::Done);
        setup.changePassword(u"not-a-profile-id"_s, u"right"_s);
        QTRY_COMPARE(setup.changes.size(), 4);
        QCOMPARE(setup.changes.last(), PasswordChange::Failed);
    }

    void removes()
    {
        Setup setup;
        QVERIFY(QDir().mkpath(setup.folder()));
        QVERIFY(setup.open());
        setup.answers.clear();
        const auto answer = [&](bool ok) { setup.answers << ok; };
        setup.backend.lock(setup.folder(), answer);
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(setup.answers, QList<bool>{true});
        setup.backend.remove(setup.folder(), answer);
        QTRY_COMPARE(setup.answers, QList<bool>({true, true}));
        QVERIFY(!QDir(setup.folder()).exists());
        QVERIFY(setup.alloy->HasOneRef());

        // Not named by an id: nothing of ours.
        const QString other = setup.directory.filePath(u"other"_s);
        QVERIFY(QDir().mkpath(other));
        setup.backend.remove(other, answer);
        QTRY_COMPARE(setup.answers, QList<bool>({true, true, false}));
        QVERIFY(QDir(other).exists());
    }

    void onlyFoldersNamedByAnId()
    {
        Setup setup;
        setup.backend.start();
        setup.unlock(setup.directory.filePath(u"school"_s));
        QVERIFY(setup.answers.isEmpty());
        QTRY_COMPARE(setup.answers, QList<bool>{false});
        // Nobody opened it, so it is locked.
        setup.backend.lock(u"school"_s, [&](bool ok) { setup.answers << ok; });
        QTRY_COMPARE(setup.answers, QList<bool>({false, true}));
    }

    void contextComesAndGoes()
    {
        Setup setup;
        QSignalSpy changed(&setup.backend, &AlloyProfileBackend::contextChanged);
        QVERIFY(!setup.backend.context(setup.id));
        QVERIFY(setup.open());
        QVERIFY(setup.backend.context(setup.id));
        QCOMPARE(changed.size(), 1);
        QCOMPARE(changed.first().first().toUuid(), setup.id);
        QVERIFY(!setup.backend.context(QUuid::createUuid()));

        QSignalSpy byItself(&setup.backend, &AlloyProfileBackend::lockedByItself);
        setup.alloy->state = ALLOY_PROFILE_LOCKED;
        setup.alloy->handler->OnLocked(ALLOY_LOCK_IDLE, ALLOY_SETTINGS_OK);
        QVERIFY(!setup.backend.context(setup.id));
        QCOMPARE(byItself.size(), 1);
        QCOMPARE(byItself.first().first().toUuid(), setup.id);
    }

    void listsRecords()
    {
        Setup setup;
        setup.alloy->records = {new FakeSiteRecord("wikipedia.org", 1'700'000'000'123'456),
                                new FakeSiteRecord("example.org", 0)};
        QVERIFY(setup.open());
        setup.list();
        const QList<SiteRecord> expected{
                {u"wikipedia.org"_s, QDateTime::fromMSecsSinceEpoch(1'700'000'000'123)},
                {u"example.org"_s, std::nullopt},
        };
        QCOMPARE(setup.listed.size(), 1);
        QVERIFY(setup.listed.first() == expected);
    }

    // Alloy refuses while it forgets another site.
    void listsRecordsWhenAlloyIsBusy()
    {
        Setup setup;
        setup.alloy->records = {new FakeSiteRecord("wikipedia.org", 0)};
        setup.alloy->refusedListings = 2;
        QVERIFY(setup.open());
        setup.list();
        QTRY_COMPARE(setup.listed.size(), 1);
        QVERIFY(setup.listed.first());
        QCOMPARE(setup.listed.first()->size(), 1);
        QCOMPARE(setup.alloy->listings, 3);
    }

    void readsDetailsAndRetries()
    {
        Setup setup;
        setup.alloy->records = {new FakeSiteRecord("wikipedia.org", 0)};
        QVERIFY(setup.open());
        setup.alloy->refusedListings = 2;
        QList<std::optional<SiteRecordDetails>> replies;
        setup.backend.details(setup.id, u"wikipedia.org"_s,
                              [&](const auto &details) { replies << details; });
        QTRY_COMPARE(replies.size(), 1);
        QVERIFY(replies.first());
        QCOMPARE(*replies.first(), (SiteRecordDetails{0, 0, 0}));
        QCOMPARE(setup.alloy->listings, 3);
        QCOMPARE(setup.backend.memoryTime(), std::chrono::seconds(std::chrono::weeks(1)));
        setup.backend.details(setup.id, u"missing.test"_s,
                              [&](const auto &details) { replies << details; });
        QCOMPARE(replies.size(), 2);
        QVERIFY(!replies.last());
    }

    void queriesCannotCrossUnlocks_data()
    {
        QTest::addColumn<bool>("details");
        QTest::newRow("catalogue") << false;
        QTest::newRow("details") << true;
    }

    void queriesCannotCrossUnlocks()
    {
        QFETCH(bool, details);
        Setup setup;
        QVERIFY(setup.open());
        setup.alloy->holdListings = true;
        QList<bool> results;
        if (details)
            setup.backend.details(setup.id, u"wikipedia.org"_s,
                                  [&](const auto &answer) { results << answer.has_value(); });
        else
            setup.backend.list(setup.id,
                               [&](const auto &answer) { results << answer.has_value(); });
        QCOMPARE(setup.alloy->waitingListings.size(), 1u);
        setup.backend.lock(setup.folder(), [](bool) { });
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        setup.answers.clear();
        QVERIFY(setup.open());
        setup.alloy->records = {new FakeSiteRecord("wikipedia.org", 0)};
        setup.alloy->answerListings(ALLOY_SETTINGS_OK);
        QCOMPARE(results, QList<bool>{false});
    }

    void recordsThatCannotBeRead()
    {
        Setup setup;
        setup.list();
        QVERIFY(setup.listed.isEmpty());
        QTRY_COMPARE(setup.listed.size(), 1);
        QVERIFY(!setup.listed.takeFirst());

        QVERIFY(setup.open());
        setup.alloy->refusedListings = 1000;
        setup.list();
        QTRY_COMPARE(setup.listed.size(), 1);
        QVERIFY(!setup.listed.takeFirst());

        // Locked while it waits for the next try.
        setup.list();
        setup.backend.lock(setup.folder(), [](bool) { });
        const int listings = setup.alloy->listings;
        QTRY_COMPARE(setup.listed.size(), 1);
        QVERIFY(!setup.listed.first());
        QCOMPARE(setup.alloy->listings, listings);
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
    }

    void forgets()
    {
        Setup setup;
        setup.alloy->records = {new FakeSiteRecord("wikipedia.org", 0)};
        QList<bool> forgotten;
        const auto answer = [&](bool ok) { forgotten << ok; };
        setup.backend.forget(setup.id, u"wikipedia.org"_s, answer);
        QTRY_COMPARE(forgotten, QList<bool>{false});
        QVERIFY(setup.alloy->deleted.empty());

        QVERIFY(setup.open());
        setup.backend.forget(setup.id, u"wikipedia.org"_s, answer);
        QTRY_COMPARE(forgotten, QList<bool>({false, true}));
        QCOMPARE(setup.alloy->deleted, std::string("https://wikipedia.org/"));
        setup.alloy->deletionResult = ALLOY_SETTINGS_IO;
        setup.backend.forget(setup.id, u"wikipedia.org"_s, answer);
        QTRY_COMPARE(forgotten, QList<bool>({false, true, false}));
    }

    void waitsForDeletionBarrier_data()
    {
        QTest::addColumn<bool>("all");
        QTest::addColumn<int>("result");
        for (bool all : {false, true}) {
            for (int result : {-1, int(ALLOY_SETTINGS_CANCELLED), int(ALLOY_SETTINGS_CONFLICT)})
                QTest::addRow("%s/%d", all ? "all" : "site", result) << all << result;
        }
    }

    void waitsForDeletionBarrier()
    {
        QFETCH(bool, all);
        QFETCH(int, result);
        Setup setup;
        QVERIFY(setup.open());
        setup.alloy->records = {new FakeSiteRecord("wikipedia.org", 0)};
        setup.alloy->holdListingsAfterDeletion = true;
        setup.alloy->acceptDeletions = result != -1;
        if (result >= 0)
            setup.alloy->deletionResult = static_cast<alloy_site_settings_result_t>(result);
        setup.forget(all);
        QVERIFY(setup.forgotten.isEmpty());
        QTRY_COMPARE(setup.alloy->waitingListings.size(), 1);
        QCOMPARE(setup.alloy->deletions, 1);
        QVERIFY(setup.forgotten.isEmpty());

        setup.alloy->deletionResult = ALLOY_SETTINGS_OK;
        setup.alloy->acceptDeletions = true;
        setup.alloy->answerListings(ALLOY_SETTINGS_OK);
        QTRY_COMPARE(setup.forgotten, QList<bool>{true});
        QCOMPARE(setup.alloy->deletions, 2);
        QCOMPARE(setup.alloy->allDeletions, all ? 2 : 0);
    }

    void deletionFailureIsNotRetried_data()
    {
        QTest::addColumn<int>("result");
        for (int result : {ALLOY_SETTINGS_INVALID, ALLOY_SETTINGS_IO, ALLOY_SETTINGS_INTEGRITY})
            QTest::addRow("%d", result) << result;
    }

    void deletionFailureIsNotRetried()
    {
        QFETCH(int, result);
        Setup setup;
        QVERIFY(setup.open());
        setup.alloy->records = {new FakeSiteRecord("wikipedia.org", 0)};
        setup.alloy->deletionResult = static_cast<alloy_site_settings_result_t>(result);
        setup.forget(false);
        QTRY_COMPARE(setup.forgotten, QList<bool>{false});
        QCOMPARE(setup.alloy->deletions, 1);
        QCOMPARE(setup.alloy->listings, 1);
    }

    void deletionDoesNotCrossAnUnlock()
    {
        Setup setup;
        QVERIFY(setup.open());
        setup.alloy->records = {new FakeSiteRecord("wikipedia.org", 0)};
        setup.alloy->deletionResult = ALLOY_SETTINGS_CANCELLED;
        setup.alloy->holdListingsAfterDeletion = true;
        setup.forget(false);
        QTRY_COMPARE(setup.alloy->waitingListings.size(), 1);
        setup.backend.lock(setup.folder(), [](bool) { });
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        setup.unlock(setup.folder());
        QTRY_VERIFY(setup.backend.context(setup.id));
        setup.alloy->deletionResult = ALLOY_SETTINGS_OK;
        setup.alloy->answerListings(ALLOY_SETTINGS_OK);
        QTRY_COMPARE(setup.forgotten, QList<bool>{false});
        QCOMPARE(setup.alloy->deletions, 1);
    }

    void siteAlreadyGoneAtTheBarrier()
    {
        Setup setup;
        QVERIFY(setup.open());
        setup.alloy->holdListings = true;
        setup.forget(false);
        QVERIFY(setup.forgotten.isEmpty());
        QCOMPARE(setup.alloy->deletions, 0);
        setup.alloy->answerListings(ALLOY_SETTINGS_OK);
        QTRY_COMPARE(setup.forgotten, QList<bool>{true});
        QCOMPARE(setup.alloy->deletions, 0);
    }

    void refusedAdmissionIsRetried()
    {
        Setup setup;
        QVERIFY(setup.open());
        setup.alloy->records = {new FakeSiteRecord("wikipedia.org", 0)};
        setup.alloy->acceptListings = false;
        setup.forget(false);
        QTRY_VERIFY(setup.alloy->listings >= 2);
        QVERIFY(setup.forgotten.isEmpty());
        QCOMPARE(setup.alloy->deletions, 0);
        setup.alloy->acceptListings = true;
        QTRY_COMPARE(setup.forgotten, QList<bool>{true});
        QCOMPARE(setup.alloy->deletions, 1);
    }

    void failedAdmissionDoesNotMeanAbsent()
    {
        Setup setup;
        QVERIFY(setup.open());
        setup.alloy->holdListings = true;
        setup.forget(false);
        setup.alloy->answerListings(ALLOY_SETTINGS_IO);
        QTRY_COMPARE(setup.forgotten, QList<bool>{false});
        QCOMPARE(setup.alloy->deletions, 0);
    }

    void forgetsADamagedSite()
    {
        Setup setup;
        QVERIFY(setup.open());
        setup.alloy->holdListings = true;
        setup.forget(false);
        // Its details can't be read.
        setup.alloy->answerListings(ALLOY_SETTINGS_INTEGRITY);
        QTRY_COMPARE(setup.forgotten, QList<bool>{true});
        QCOMPARE(setup.alloy->deleted, std::string("https://wikipedia.org/"));
        QCOMPARE(setup.alloy->deletions, 1);
    }

    void oldCompletionDoesNotCrossAnUnlock()
    {
        Setup setup;
        QVERIFY(setup.open());
        setup.alloy->records = {new FakeSiteRecord("wikipedia.org", 0)};
        setup.alloy->holdDeletions = true;
        setup.forget(false);
        QTRY_COMPARE(setup.alloy->waitingDeletions.size(), 1);
        setup.backend.lock(setup.folder(), [](bool) { });
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        setup.unlock(setup.folder());
        QTRY_VERIFY(setup.backend.context(setup.id));
        setup.alloy->waitingDeletions.front()->OnComplete(ALLOY_SETTINGS_OK, false);
        QTRY_COMPARE(setup.forgotten, QList<bool>{false});
        QCOMPARE(setup.alloy->deletions, 1);
    }

    void catalogueMatchesCanonicalSites_data()
    {
        QTest::addColumn<QString>("listed");
        QTest::addColumn<QString>("site");
        QTest::addColumn<bool>("deletes");
        QTest::newRow("domain") << u"wikipedia.org"_s << u"wikipedia.org"_s << true;
        QTest::newRow("subdomain") << u"wikipedia.org"_s << u"en.wikipedia.org"_s << true;
        QTest::newRow("ipv4") << u"127.0.0.1"_s << u"127.0.0.1"_s << true;
        QTest::newRow("ipv6") << u"2001:db8::1"_s << u"2001:db8::1"_s << true;
        QTest::newRow("encoded domain") << u"xn--bcher-kva.de"_s << u"xn--bcher-kva.de"_s << true;
        QTest::newRow("unicode domain") << u"xn--bcher-kva.de"_s << u"b\u00fccher.de"_s << true;
        QTest::newRow("exact trailing dot")
                << u"school.localhost."_s << u"school.localhost."_s << true;
        QTest::newRow("distinct trailing dot")
                << u"school.localhost."_s << u"school.localhost"_s << false;
    }

    void catalogueMatchesCanonicalSites()
    {
        QFETCH(QString, listed);
        QFETCH(QString, site);
        QFETCH(bool, deletes);
        const std::string domain = listed.toStdString();
        Setup setup;
        QVERIFY(setup.open());
        setup.alloy->records = {new FakeSiteRecord(domain.c_str(), 0)};
        setup.alloy->recordDomains.insert(u"en.wikipedia.org"_s, u"wikipedia.org"_s);
        setup.backend.forget(setup.id, site, [&](bool ok) { setup.forgotten << ok; });
        QTRY_COMPARE(setup.forgotten, QList<bool>{true});
        QCOMPARE(setup.alloy->deletions, deletes ? 1 : 0);
    }

    void finishCancelsPendingDeletion()
    {
        Setup setup;
        QVERIFY(setup.open());
        setup.alloy->holdListings = true;
        setup.forget(true);
        QCOMPARE(setup.alloy->waitingListings.size(), 1);
        QTimer::singleShot(0, &setup.backend, [&] {
            setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        });
        setup.backend.finish();
        QCOMPARE(setup.forgotten, QList<bool>{false});
        setup.alloy->answerListings(ALLOY_SETTINGS_OK);
        QCOMPARE(setup.forgotten, QList<bool>{false});
        QCOMPARE(setup.alloy->deletions, 0);
    }

    void destructionCancelsPendingDeletion()
    {
        QList<bool> forgotten;
        CefRefPtr<FakeAlloyProfile> native;
        {
            Setup setup;
            QVERIFY(setup.open());
            native = setup.alloy;
            native->holdListings = true;
            setup.backend.forgetAll(setup.id, [&](bool ok) { forgotten << ok; });
            QCOMPARE(native->waitingListings.size(), 1);
        }
        QCOMPARE(forgotten, QList<bool>{false});
        native->answerListings(ALLOY_SETTINGS_OK);
        QCOMPARE(forgotten, QList<bool>{false});
        QCOMPARE(native->deletions, 0);
    }

    void finishWaitsUntilItIsLocked()
    {
        Setup setup;
        QVERIFY(setup.open());
        QTimer::singleShot(100, &setup.backend, [&] {
            setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        });
        setup.backend.finish();
        QCOMPARE(setup.alloy->state.load(), ALLOY_PROFILE_LOCKED);
        QVERIFY(setup.alloy->HasOneRef());
    }
};

QTEST_GUILESS_MAIN(TestAlloyProfileBackend)
#include "tst_alloyprofilebackend.moc"
