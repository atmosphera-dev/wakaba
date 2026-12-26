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
            result.makeContext = [](CefRefPtr<AlloyProfile>, AlloyCalls::ContextReady ready) {
                ready(true, nullptr);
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

        const QUuid id = QUuid::createUuid();
        QTemporaryDir directory;
        CefRefPtr<FakeAlloyProfile> alloy = new FakeAlloyProfile;
        QList<bool> answers;
        QList<std::optional<QList<SiteRecord>>> listed;
        AlloyProfileBackend backend{calls(), {}};
    };

private slots:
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
        QList<bool> forgotten;
        const auto answer = [&](bool ok) { forgotten << ok; };
        setup.backend.forget(setup.id, u"wikipedia.org"_s, answer);
        QTRY_COMPARE(forgotten, QList<bool>{false});
        QVERIFY(setup.alloy->deleted.empty());

        QVERIFY(setup.open());
        setup.backend.forget(setup.id, u"wikipedia.org"_s, answer);
        QCOMPARE(forgotten, QList<bool>({false, true}));
        QCOMPARE(setup.alloy->deleted, std::string("https://wikipedia.org/"));
        setup.alloy->deletionResult = ALLOY_SETTINGS_IO;
        setup.backend.forget(setup.id, u"wikipedia.org"_s, answer);
        QCOMPARE(forgotten, QList<bool>({false, true, false}));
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
