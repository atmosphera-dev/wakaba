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
using namespace std::chrono_literals;

namespace {

struct Setup
{
    AlloyCalls calls()
    {
        AlloyCalls result;
        result.open = [this](const QString &) { return CefRefPtr<AlloyProfile>(native); };
        result.makeContext = [](CefRefPtr<AlloyProfile>, AlloyCalls::Sites, AlloyCalls::ContextReady ready) {
            ready(true, nullptr);
        };
        result.flushCookies = [this](CefRefPtr<CefRequestContext>, std::function<void()> done) {
            events << u"flush"_s;
            flushes.push_back(std::move(done));
            return true;
        };
        return result;
    }

    explicit Setup(ProfileTimes times = {}) : backend(calls(), times)
    {
        native->records = {new FakeSiteRecord("wikipedia.org", 0)};
        native->holdDeletions = true;
        backend.start();
    }

    QString folder() const { return directory.filePath(idToText(id)); }
    bool unlock()
    {
        QString password = u"record-drain-test"_s;
        std::optional<bool> answer;
        backend.unlock(folder(), Password::take(password), [&](bool ok) { answer = ok; });
        return QTest::qWaitFor([&] { return answer.has_value(); }) && *answer;
    }

    void forget(bool all, const QString &label)
    {
        const auto completed = [this, label](bool ok) {
            events << label;
            forgotten << ok;
        };
        if (all)
            backend.forgetAll(id, completed);
        else
            backend.forget(id, u"wikipedia.org"_s, completed);
    }

    QTemporaryDir directory;
    const QUuid id = QUuid::createUuid();
    CefRefPtr<FakeAlloyProfile> native = new FakeAlloyProfile;
    QStringList events;
    QList<bool> forgotten;
    std::vector<std::function<void()>> flushes;
    AlloyProfileBackend backend;
};

} // namespace

class TestRecordDraining : public QObject
{
    Q_OBJECT

private slots:
    void acceptedAnswersPrecedeFlushAndNativeLock()
    {
        Setup setup;
        QVERIFY(setup.unlock());
        setup.forget(false, u"site"_s);
        setup.forget(true, u"all"_s);
        QTRY_COMPARE(setup.native->waitingDeletions.size(), 2u);
        QList<bool> locked;
        setup.backend.lockGracefully(setup.folder(), [&](bool ok) { locked << ok; });
        QVERIFY(!setup.backend.context(setup.id));
        QVERIFY(setup.events.isEmpty());
        QCOMPARE(setup.native->lockTries, 0);

        setup.native->waitingDeletions[0]->OnComplete(ALLOY_SETTINGS_OK, false);
        QCOMPARE(setup.events, QStringList{u"site"_s});
        QCOMPARE(setup.native->lockTries, 0);
        setup.native->waitingDeletions[1]->OnComplete(ALLOY_SETTINGS_OK, false);
        QTRY_COMPARE(setup.events, (QStringList{u"site"_s, u"all"_s, u"flush"_s}));
        QCOMPARE(setup.forgotten, (QList<bool>{true, true}));
        QCOMPARE(setup.native->lockTries, 0);
        setup.flushes.front()();
        QCOMPARE(setup.native->lockTries, 1);
        QVERIFY(locked.isEmpty());
        setup.native->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(locked, QList<bool>{true});
    }

    void drainingRejectsNewIntentsIncludingACompletionReentry()
    {
        Setup setup;
        QVERIFY(setup.unlock());
        QList<bool> reentered;
        setup.backend.forget(setup.id, u"wikipedia.org"_s, [&](bool ok) {
            setup.forgotten << ok;
            setup.backend.forgetAll(setup.id, [&](bool value) { reentered << value; });
        });
        QTRY_COMPARE(setup.native->waitingDeletions.size(), 1u);
        setup.backend.lockGracefully(setup.folder(), [](bool) { });
        setup.forget(true, u"rejected"_s);
        QTRY_COMPARE(setup.forgotten, QList<bool>{false});
        QCOMPARE(setup.native->deletions, 1);
        setup.native->waitingDeletions.front()->OnComplete(ALLOY_SETTINGS_OK, false);
        QTRY_COMPARE(reentered, QList<bool>{false});
        QCOMPARE(setup.forgotten, (QList<bool>{false, true}));
        QCOMPARE(setup.native->deletions, 1);
        QTRY_COMPARE(setup.flushes.size(), 1u);
    }

    void conflictAdmissionStillCompletesWhileBrowsingIsRetired()
    {
        Setup setup;
        QVERIFY(setup.unlock());
        setup.native->acceptDeletions = false;
        setup.native->holdListingsAfterDeletion = true;
        setup.forget(false, u"forgotten"_s);
        QTRY_COMPARE(setup.native->waitingListings.size(), 1u);
        setup.backend.lockGracefully(setup.folder(), [](bool) { });
        QVERIFY(!setup.backend.context(setup.id));
        QVERIFY(setup.forgotten.isEmpty());
        QVERIFY(setup.flushes.empty());
        setup.native->acceptDeletions = true;
        setup.native->holdListings = false;
        setup.native->answerListings(ALLOY_SETTINGS_OK);
        QTRY_COMPARE(setup.native->waitingDeletions.size(), 1u);
        QVERIFY(setup.flushes.empty());
        setup.native->waitingDeletions.front()->OnComplete(ALLOY_SETTINGS_OK, false);
        QTRY_COMPARE(setup.events, (QStringList{u"forgotten"_s, u"flush"_s}));
        QCOMPARE(setup.forgotten, QList<bool>{true});
    }

    void safetyCancelsWithoutWaitingAndOldCompletionCannotCrossUnlock()
    {
        Setup setup;
        QVERIFY(setup.unlock());
        setup.forget(false, u"cancelled"_s);
        QTRY_COMPARE(setup.native->waitingDeletions.size(), 1u);
        const auto late = setup.native->waitingDeletions.front();
        setup.backend.lockGracefully(setup.folder(), [](bool) { });
        setup.backend.lock(setup.folder(), [](bool) { });
        QCOMPARE(setup.forgotten, QList<bool>{false});
        QVERIFY(setup.flushes.empty());
        QCOMPARE(setup.native->lockTries, 1);
        setup.native->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QVERIFY(setup.unlock());
        setup.forget(true, u"fresh"_s);
        QTRY_COMPARE(setup.native->waitingDeletions.size(), 2u);
        late->OnComplete(ALLOY_SETTINGS_OK, false);
        QCOMPARE(setup.forgotten, QList<bool>{false});
        QCOMPARE(setup.native->lockTries, 1);
        setup.native->waitingDeletions.back()->OnComplete(ALLOY_SETTINGS_OK, false);
        QCOMPARE(setup.forgotten, (QList<bool>{false, true}));
        QVERIFY(setup.flushes.empty());
    }

    void nativeSafetyAcknowledgementAlsoCancelsADrain()
    {
        Setup setup;
        QVERIFY(setup.unlock());
        setup.native->holdListings = true;
        setup.forget(true, u"cancelled"_s);
        setup.backend.lockGracefully(setup.folder(), [](bool) { });
        setup.native->state = ALLOY_PROFILE_LOCKED;
        setup.native->handler->OnLocked(ALLOY_LOCK_SCREEN, ALLOY_SETTINGS_OK);
        QCOMPARE(setup.forgotten, QList<bool>{false});
        QVERIFY(setup.flushes.empty());
        setup.native->answerListings(ALLOY_SETTINGS_OK);
        QCOMPARE(setup.native->deletions, 0);
        QCOMPARE(setup.forgotten, QList<bool>{false});
    }

    void unfinishedGracefulLockDoesNotInventOrDiscardAnAnswer()
    {
        ProfileTimes times;
        times.lockPatience = 0ms;
        Setup setup(times);
        QVERIFY(setup.unlock());
        setup.forget(false, u"forgotten"_s);
        QTRY_COMPARE(setup.native->waitingDeletions.size(), 1u);
        QList<bool> locked;
        QSignalSpy byItself(&setup.backend, &AlloyProfileBackend::lockedByItself);
        setup.backend.lockGracefully(setup.folder(), [&](bool ok) { locked << ok; });
        QTRY_COMPARE(locked, QList<bool>{false});
        QVERIFY(setup.forgotten.isEmpty());
        QCOMPARE(setup.native->lockTries, 0);
        setup.native->waitingDeletions.front()->OnComplete(ALLOY_SETTINGS_OK, false);
        QCOMPARE(setup.forgotten, QList<bool>{true});
        QTRY_COMPARE(setup.flushes.size(), 1u);
        setup.flushes.front()();
        setup.native->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(byItself.size(), 1);
        QCOMPARE(locked, QList<bool>{false});
    }

    void aRealDeletionFailureAnswersBeforeGracefulLockContinues()
    {
        Setup setup;
        QVERIFY(setup.unlock());
        setup.forget(true, u"failed"_s);
        QTRY_COMPARE(setup.native->waitingDeletions.size(), 1u);
        setup.backend.lockGracefully(setup.folder(), [](bool) { });
        setup.native->waitingDeletions.front()->OnComplete(ALLOY_SETTINGS_IO, false);
        QCOMPARE(setup.forgotten, QList<bool>{false});
        QTRY_COMPARE(setup.events, (QStringList{u"failed"_s, u"flush"_s}));
        QCOMPARE(setup.native->deletions, 1);
    }
};

QTEST_GUILESS_MAIN(TestRecordDraining)
#include "tst_recorddraining.moc"
