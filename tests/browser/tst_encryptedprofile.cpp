// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "encryptedprofile.h"

#include <QScopeGuard>
#include "fakealloyprofile.h"
#include "contexts_p.h"

#include <QDir>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QPointer>

#include <memory>

using namespace wakaba;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

using LockReason = ProfileSession::LockReason;

namespace {

Password passwordOf(QString text)
{
    return Password::take(text);
}

} // namespace

class TestEncryptedProfile : public QObject
{
    Q_OBJECT

private:
    static constexpr qint64 week = 7 * 24 * 60 * 60;

    // One profile, with everything it asks Alloy for in the test's hands.
    struct Setup
    {
        explicit Setup(const ProfileTimes &times = {}, bool canChange = true)
            : canChangePassword(canChange), profile(folder(), calls(), times, workers)
        {
        }

        ~Setup()
        {
            mayChange.release(10);
            workers.waitForDone();
        }

        QString folder() const { return directory.filePath(u"one"_s); }

        AlloyCalls calls()
        {
            AlloyCalls result;
            result.create = [this](const QString &path, const CefString &password) {
                alloy->passwordMemory = password.c_str();
                QDir().mkpath(path);
                if (!createWorks)
                    return CefRefPtr<AlloyProfile>();
                alloy->state = ALLOY_PROFILE_UNLOCKED;
                return CefRefPtr<AlloyProfile>(alloy);
            };
            result.open = [this](const QString &) {
                ++opened;
                return openWorks ? CefRefPtr<AlloyProfile>(alloy) : nullptr;
            };
            if (canChangePassword) {
                // In a worker, like in the engine.
                result.changePassword = [this](CefRefPtr<AlloyProfile> profile,
                                               const CefString &current, const CefString &next) {
                    changeThread = QThread::currentThread();
                    changed = profile.get() == alloy.get();
                    passwords = {current.c_str(), next.c_str()};
                    texts = {QString::fromStdU16String(current.ToString16()),
                             QString::fromStdU16String(next.ToString16())};
                    changeStarted.release();
                    mayChange.acquire();
                    return changeEndsWith;
                };
            }
            result.makeContext = [this](CefRefPtr<AlloyProfile>, AlloyCalls::Sites,
                                        AlloyCalls::ContextReady ready) {
                contexts.push_back(ready);
            };
            result.flushCookies = [this](CefRefPtr<CefRequestContext>, std::function<void()> done) {
                ++flushTries;
                retiredWhenFlushed = profile.context() == nullptr;
                if (!acceptsFlush)
                    return false;
                flushes.push_back(std::move(done));
                return true;
            };
            return result;
        }

        void unlock(const char16_t *text = u"right")
        {
            QString copy = QString::fromUtf16(text);
            profile.unlock(Password::take(copy), [this](bool ok) { answers << ok; });
        }

        void create()
        {
            QString text = u"right"_s;
            profile.create(Password::take(text), [this](bool ok) { answers << ok; });
        }

        void change()
        {
            profile.changePassword(passwordOf(u"right"_s), passwordOf(u"new"_s),
                                   [this](PasswordChange result) { changes << result; });
        }

        void lock()
        {
            profile.lock([this](bool ok) { lockAnswers << ok; });
        }

        bool waitForContext() const
        {
            return QTest::qWaitFor([&] { return !contexts.empty(); });
        }

        // Alloy made the context. There is none here, only the news of it.
        void giveContext(bool ok = true) { contexts.back()(ok, nullptr); }

        bool open()
        {
            unlock();
            if (!waitForContext())
                return false;
            giveContext();
            return answers == QList<bool>{true} && profile.context();
        }

        QTemporaryDir directory;
        QThreadPool workers;
        CefRefPtr<FakeAlloyProfile> alloy = new FakeAlloyProfile;
        const bool canChangePassword;
        QThread *changeThread = nullptr;
        bool changed = false;
        std::pair<const char16_t *, const char16_t *> passwords;
        QStringList texts;
        QSemaphore changeStarted;
        QSemaphore mayChange;
        PasswordChange changeEndsWith = PasswordChange::Done;
        QList<PasswordChange> changes;
        bool createWorks = true;
        bool openWorks = true;
        std::atomic<int> opened = 0;
        std::vector<AlloyCalls::ContextReady> contexts;
        QList<bool> answers;
        QList<bool> lockAnswers;
        int flushTries = 0;
        bool acceptsFlush = true;
        bool retiredWhenFlushed = false;
        std::vector<std::function<void()>> flushes;
        EncryptedProfile profile;
    };

private slots:
    void activityFromAnOldContextDoesNotCreditAFreshUnlock()
    {
        Setup setup;
        QVERIFY(setup.open());
        const auto oldActivity = setup.profile.context()->native().activity;
        setup.lock();
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_VERIFY(setup.profile.isLocked());
        setup.contexts.clear();
        setup.answers.clear();
        QVERIFY(setup.open());
        oldActivity();
        QCOMPARE(setup.alloy->activities, 0);
        setup.profile.context()->native().activity();
        QCOMPARE(setup.alloy->activities, 1);
    }

    void oldLockReplyCannotReportLossDuringANewGracefulFlush()
    {
        Setup setup;
        QVERIFY(setup.open());
        setup.lock();
        const auto oldReply = setup.alloy->waitingLocks.front();
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_VERIFY(setup.profile.isLocked());
        setup.contexts.clear();
        setup.answers.clear();
        QVERIFY(setup.open());
        setup.profile.lockGracefully([](bool) { });
        QSignalSpy lost(&setup.profile, &EncryptedProfile::changesLost);
        oldReply->OnComplete(ALLOY_SETTINGS_IO);
        QCOMPARE(lost.size(), 0);
        QCOMPARE(setup.alloy->lockTries, 1);
    }

    void nativeSafetyAcknowledgesAPendingSafetyRequest()
    {
        Setup setup;
        QVERIFY(setup.open());
        setup.lock();
        setup.alloy->state = ALLOY_PROFILE_LOCKED;
        setup.alloy->handler->OnLocked(ALLOY_LOCK_SLEEP, ALLOY_SETTINGS_OK);
        QTRY_COMPARE(setup.lockAnswers, QList<bool>{true});
        QVERIFY(setup.profile.isLocked());
    }

    void oldNativeSafetyHandlerCannotRetireAFreshUnlock()
    {
        Setup setup;
        QVERIFY(setup.open());
        const auto oldHandler = setup.alloy->handler;
        setup.lock();
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_VERIFY(setup.profile.isLocked());
        setup.contexts.clear();
        setup.answers.clear();
        QVERIFY(setup.open());
        const QPointer<BrowsingContext> current = setup.profile.context();
        QSignalSpy locked(&setup.profile, &EncryptedProfile::lockedByItself);
        oldHandler->OnLocked(ALLOY_LOCK_SLEEP, ALLOY_SETTINGS_OK);
        QCOMPARE(setup.profile.context(), current.data());
        QCOMPARE(locked.size(), 0);
        QCOMPARE(setup.alloy->lockTries, 1);
    }

    void nativeSafetyAfterFlushKeepsItsActualReason()
    {
        Setup setup;
        QVERIFY(setup.open());
        QSignalSpy locked(&setup.profile, &EncryptedProfile::lockedByItself);
        setup.profile.lockGracefully([&](bool ok) { setup.lockAnswers << ok; });
        setup.flushes.front()();
        QCOMPARE(setup.alloy->lockTries, 1);
        setup.alloy->state = ALLOY_PROFILE_LOCKED;
        setup.alloy->handler->OnLocked(ALLOY_LOCK_SLEEP, ALLOY_SETTINGS_OK);
        QTRY_COMPARE(locked.size(), 1);
        QCOMPARE(locked.first().first().value<LockReason>(), LockReason::Sleep);
        QTRY_COMPARE(setup.lockAnswers, QList<bool>{true});
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QCOMPARE(setup.lockAnswers, QList<bool>{true});
    }

    void gracefulLockAwaitsFlushEventButNotAsALockAcknowledgement()
    {
        Setup setup;
        QVERIFY(setup.open());
        setup.profile.lockGracefully([&](bool ok) { setup.lockAnswers << ok; });
        QVERIFY(!setup.profile.context());
        QCOMPARE(setup.flushTries, 1);
        QVERIFY(setup.retiredWhenFlushed);
        QCOMPARE(setup.alloy->lockTries, 0);
        QVERIFY(setup.lockAnswers.isEmpty());
        const auto completed = setup.flushes.front();
        completed();
        QCOMPARE(setup.alloy->lockTries, 1);
        QVERIFY(setup.lockAnswers.isEmpty());
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(setup.lockAnswers, QList<bool>{true});
        completed();
        QCOMPARE(setup.alloy->lockTries, 1);
    }

    void gracefulLockWaitsForPendingPageCreationToEnd()
    {
        Setup setup;
        QVERIFY(setup.open());
        OpenPages *pages = setup.profile.context()->native().pages;
        pages->creating();
        setup.profile.lockGracefully([&](bool ok) { setup.lockAnswers << ok; });
        QCOMPARE(setup.flushTries, 0);
        QCOMPARE(setup.alloy->lockTries, 0);
        QVERIFY(pages->isClosingNow());
        pages->notCreated();
        QCOMPARE(setup.flushTries, 1);
        QCOMPARE(setup.alloy->lockTries, 0);
        setup.flushes.front()();
        QCOMPARE(setup.alloy->lockTries, 1);
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(setup.lockAnswers, QList<bool>{true});
    }

    void refusedFlushDoesNotInventAnAcknowledgement()
    {
        Setup setup;
        QVERIFY(setup.open());
        setup.acceptsFlush = false;
        setup.profile.lockGracefully([&](bool ok) { setup.lockAnswers << ok; });
        QCOMPARE(setup.flushTries, 1);
        QCOMPARE(setup.alloy->lockTries, 1);
        QVERIFY(setup.lockAnswers.isEmpty());
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(setup.lockAnswers, QList<bool>{true});
    }

    void safetyLockBypassesAnUnansweredFlush()
    {
        Setup setup;
        QVERIFY(setup.open());
        setup.profile.lockGracefully([&](bool ok) { setup.lockAnswers << ok; });
        QCOMPARE(setup.alloy->lockTries, 0);
        setup.lock();
        QCOMPARE(setup.alloy->lockTries, 1);
        setup.flushes.front()();
        QCOMPARE(setup.alloy->lockTries, 1);
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(setup.lockAnswers, QList<bool>({true, true}));
    }

    void oldFlushCannotAdvanceTheNextUnlock()
    {
        Setup setup;
        QVERIFY(setup.open());
        setup.profile.lockGracefully([](bool) { });
        const auto oldFlush = setup.flushes.front();
        setup.lock();
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_VERIFY(setup.profile.isLocked());
        setup.contexts.clear();
        setup.answers.clear();
        QVERIFY(setup.open());
        setup.profile.lockGracefully([](bool) { });
        QCOMPARE(setup.flushTries, 2);
        oldFlush();
        QCOMPARE(setup.alloy->lockTries, 1);
        setup.flushes.back()();
        QCOMPARE(setup.alloy->lockTries, 2);
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_VERIFY(setup.profile.isLocked());
    }

    void nativeSafetyAcknowledgementOvertakesPendingFlush()
    {
        Setup setup;
        QVERIFY(setup.open());
        QSignalSpy locked(&setup.profile, &EncryptedProfile::lockedByItself);
        setup.profile.lockGracefully([&](bool ok) { setup.lockAnswers << ok; });
        setup.alloy->state = ALLOY_PROFILE_LOCKED;
        setup.alloy->handler->OnLocked(ALLOY_LOCK_SLEEP, ALLOY_SETTINGS_OK);
        QTRY_COMPARE(setup.lockAnswers, QList<bool>{true});
        QCOMPARE(locked.size(), 1);
        QCOMPARE(locked.first().first().value<LockReason>(), LockReason::Sleep);
        setup.flushes.front()();
        QCOMPARE(setup.alloy->lockTries, 0);
    }

    void lateSafetyAfterFlushNonAnswerKeepsItsActualReason()
    {
        ProfileTimes times;
        times.lockPatience = 0ms;
        Setup setup(times);
        QVERIFY(setup.open());
        QSignalSpy locked(&setup.profile, &EncryptedProfile::lockedByItself);
        setup.profile.lockGracefully([&](bool ok) { setup.lockAnswers << ok; });
        QTRY_COMPARE(setup.lockAnswers, QList<bool>{false});
        QVERIFY(!setup.profile.isLocked());
        setup.alloy->state = ALLOY_PROFILE_LOCKED;
        setup.alloy->handler->OnLocked(ALLOY_LOCK_SLEEP, ALLOY_SETTINGS_OK);
        QVERIFY(setup.profile.isLocked());
        QCOMPARE(locked.size(), 1);
        QCOMPARE(locked.first().first().value<LockReason>(), LockReason::Sleep);
        setup.flushes.front()();
        QCOMPARE(setup.lockAnswers, QList<bool>{false});
    }

    void systemLockPolicy()
    {
        AutoLock policy;
        QCOMPARE(systemLockReasons(policy),
                 (1 << ALLOY_LOCK_SLEEP) | (1 << ALLOY_LOCK_SCREEN)
                         | (1 << ALLOY_LOCK_USER_SWITCH));
        policy.withComputer = false;
        QCOMPARE(systemLockReasons(policy), 0);
        // Changing idle policy does not reenable a system trigger.
        policy.time = AutoLockTime::Never;
        QCOMPARE(systemLockReasons(policy), 0);
    }

    void creates()
    {
        Setup setup;
        QSignalSpy contextChanged(&setup.profile, &EncryptedProfile::contextChanged);
        setup.create();
        QVERIFY(setup.waitForContext());
        QCOMPARE(setup.alloy->decay.load(), week);
        QVERIFY(setup.answers.isEmpty());
        QVERIFY(!setup.profile.context());
        // Defaults protect the profile before its encrypted choice can be read.
        QCOMPARE(setup.alloy->idleTimes, QList<qint64>{15 * 60 * 1000});
        QCOMPARE(setup.alloy->systemReasons, QList<int>{systemLockReasons(AutoLock{})});
        QVERIFY(setup.alloy->handler);

        setup.giveContext();
        QCOMPARE(setup.answers, QList<bool>{true});
        QVERIFY(setup.profile.context());
        QCOMPARE(contextChanged.size(), 1);
        QVERIFY(!setup.profile.isLocked());
        QCOMPARE(setup.alloy->systemReasons,
                 QList<int>({systemLockReasons(AutoLock{}), systemLockReasons(AutoLock{})}));
    }

    void repeatUnlockArmsDefaultsBeforeItsWorker()
    {
        Setup setup;
        QVERIFY(setup.open());
        setup.lock();
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_VERIFY(setup.profile.isLocked());
        setup.alloy->SetSystemLockReasons(0);
        setup.contexts.clear();
        setup.answers.clear();
        QSemaphore mayBegin;
        const auto releaseWorker = qScopeGuard([&] {
            mayBegin.release();
            setup.workers.waitForDone();
        });
        setup.workers.setMaxThreadCount(1);
        setup.workers.start([&] { mayBegin.acquire(); });
        setup.unlock();
        QCOMPARE(setup.alloy->systemReasons.last(), systemLockReasons(AutoLock{}));
        QVERIFY(setup.contexts.empty());
        mayBegin.release();
        QVERIFY(setup.waitForContext());
        setup.giveContext();
        QCOMPARE(setup.answers, QList<bool>{true});
    }

    void nativeSystemLockDuringOpening_data() { alloyLocksByItself_data(); }

    void nativeSystemLockDuringOpening()
    {
        QFETCH(int, alloyReason);
        QFETCH(LockReason, reason);
        Setup setup;
        QSignalSpy locked(&setup.profile, &EncryptedProfile::lockedByItself);
        QSignalSpy published(&setup.profile, &EncryptedProfile::contextChanged);
        setup.unlock();
        QVERIFY(setup.waitForContext());
        setup.alloy->state = ALLOY_PROFILE_LOCKED;
        setup.alloy->handler->OnLocked(alloy_profile_lock_reason_t(alloyReason), ALLOY_SETTINGS_OK);
        QVERIFY(setup.profile.isLocked());
        QCOMPARE(locked.size(), 1);
        QCOMPARE(locked.first().first().value<LockReason>(), reason);
        QCOMPARE(published.size(), 0);
        const auto late = setup.contexts.back();
        setup.contexts.clear();
        setup.unlock();
        late(false, nullptr);
        QCOMPARE(setup.answers, QList<bool>{false});
        QVERIFY(setup.waitForContext());
        setup.giveContext();
        QCOMPARE(setup.answers, QList<bool>({false, true}));
        QCOMPARE(published.size(), 1);
    }

    void refusesUnlockWhenSystemPolicyCannotBeInstalled_data()
    {
        QTest::addColumn<bool>("pending");
        QTest::newRow("before context") << true;
        QTest::newRow("before publication") << false;
    }

    void refusesUnlockWhenSystemPolicyCannotBeInstalled()
    {
        QFETCH(bool, pending);
        Setup setup;
        QSignalSpy published(&setup.profile, &EncryptedProfile::contextChanged);
        if (pending)
            setup.alloy->systemPolicyWorks = false;
        setup.unlock();
        if (!pending) {
            QVERIFY(setup.waitForContext());
            setup.alloy->systemPolicyWorks = false;
            setup.giveContext();
        }
        QTRY_COMPARE(setup.alloy->lockTries, 1);
        QVERIFY(!setup.profile.context());
        QCOMPARE(published.size(), 0);
        QVERIFY(setup.answers.isEmpty());
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(setup.answers, QList<bool>{false});
    }

    void refusedCreationLeavesNothing_data()
    {
        QTest::addColumn<bool>("createWorks");
        QTest::addColumn<bool>("decayWorks");
        QTest::newRow("not created") << false << true;
        QTest::newRow("would remember for ever") << true << false;
    }

    void refusedCreationLeavesNothing()
    {
        QFETCH(bool, createWorks);
        QFETCH(bool, decayWorks);
        Setup setup;
        setup.createWorks = createWorks;
        setup.alloy->decayWorks = decayWorks;
        setup.create();
        QTRY_COMPARE(setup.answers, QList<bool>{false});
        QVERIFY(!QFileInfo::exists(setup.folder()));
        QCOMPARE(setup.alloy->state.load(), ALLOY_PROFILE_LOCKED);
        QVERIFY(setup.profile.isLocked());
    }

    void neverCreatesOverSomething()
    {
        Setup setup;
        QVERIFY(QDir().mkpath(setup.folder() + u"/data"_s));
        setup.create();
        QTRY_COMPARE(setup.answers, QList<bool>{false});
        QVERIFY(QFileInfo::exists(setup.folder() + u"/data"_s));
        QVERIFY(!setup.alloy->passwordMemory);
    }

    void unlocks()
    {
        Setup setup;
        setup.alloy->decay = week;
        QVERIFY(setup.open());
        QCOMPARE(setup.opened.load(), 1);
        QCOMPARE(setup.profile.unlocked().get(), setup.alloy.get());
        setup.profile.noteActivity();
        QCOMPARE(setup.alloy->activities, 1);
    }

    void remembersAWeekAfterEveryUnlock()
    {
        Setup setup;
        setup.alloy->decay = 5 * week;
        QVERIFY(setup.open());
        QCOMPARE(setup.alloy->decay.load(), week);
    }

    void refuses_data()
    {
        QTest::addColumn<bool>("openWorks");
        QTest::newRow("wrong password") << true;
        QTest::newRow("damaged") << false;
    }

    void refuses()
    {
        QFETCH(bool, openWorks);
        Setup setup;
        setup.openWorks = openWorks;
        setup.alloy->unlockWorks = false;
        setup.unlock();
        QTRY_COMPARE(setup.answers, QList<bool>{false});
        QVERIFY(setup.profile.isLocked());
        QVERIFY(!setup.profile.context());
        QCOMPARE(setup.contexts.size(), size_t(0));

        // The next try has the same chances as the first.
        setup.openWorks = true;
        setup.alloy->unlockWorks = true;
        setup.answers.clear();
        QVERIFY(setup.open());
    }

    // Alloy gets the memory of the password itself, not a copy that nobody overwrites.
    void passwordIsNotCopied()
    {
        Setup setup;
        QString text = u"right"_s;
        Password password = Password::take(text);
        const char16_t *memory = password.text().utf16();
        setup.profile.unlock(std::move(password), [](bool) { });
        QVERIFY(setup.waitForContext());
        QCOMPARE(setup.alloy->passwordMemory.load(), memory);
    }

    // The refusal says that the profile is locked, so it waits until that is true.
    void unlockedButUnusable_data()
    {
        QTest::addColumn<bool>("decayWorks");
        QTest::newRow("would remember for ever") << false;
        QTest::newRow("no context") << true;
    }

    void unlockedButUnusable()
    {
        QFETCH(bool, decayWorks);
        Setup setup;
        setup.alloy->decayWorks = decayWorks;
        setup.unlock();
        if (decayWorks) {
            QVERIFY(setup.waitForContext());
            setup.giveContext(false);
        }
        QTRY_COMPARE(setup.alloy->lockTries, 1);
        QTest::qWait(50);
        QVERIFY(setup.answers.isEmpty());
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(setup.answers, QList<bool>{false});
        QVERIFY(setup.profile.isLocked());
    }

    void createdButUnusable()
    {
        Setup setup;
        QSignalSpy byItself(&setup.profile, &EncryptedProfile::lockedByItself);
        setup.create();
        QVERIFY(setup.waitForContext());
        setup.giveContext(false);
        // It exists, and that is what the answer is about.
        QCOMPARE(setup.answers, QList<bool>{true});
        QCOMPARE(byItself.size(), 1);
        QCOMPARE(byItself.first().first().value<LockReason>(), LockReason::Trouble);
        setup.lock();
        QVERIFY(setup.lockAnswers.isEmpty());
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(setup.lockAnswers, QList<bool>{true});
    }

    void locks()
    {
        Setup setup;
        QVERIFY(setup.open());
        const QPointer<BrowsingContext> context = setup.profile.context();
        setup.lock();
        // Nothing can be opened from here on, long before it is locked.
        QVERIFY(!setup.profile.context());
        QVERIFY(!setup.profile.unlocked());
        QTRY_VERIFY(!context);
        QVERIFY(setup.lockAnswers.isEmpty());
        QVERIFY(!setup.profile.isLocked());
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(setup.lockAnswers, QList<bool>{true});

        // A second unlock uses the same profile, and gets another context.
        setup.answers.clear();
        setup.contexts.clear();
        QVERIFY(setup.open());
        QCOMPARE(setup.opened.load(), 1);
    }

    void locksTwiceAtOnce()
    {
        Setup setup;
        QVERIFY(setup.open());
        setup.lock();
        setup.lock();
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(setup.lockAnswers, QList<bool>({true, true}));
        setup.lock();
        QTRY_COMPARE(setup.lockAnswers, QList<bool>({true, true, true}));
        QCOMPARE(setup.alloy->lockTries, 1);
    }

    void locksWithoutEverBeingOpen()
    {
        Setup setup;
        setup.lock();
        QVERIFY(setup.lockAnswers.isEmpty());
        QTRY_COMPARE(setup.lockAnswers, QList<bool>{true});
        QCOMPARE(setup.alloy->lockTries, 0);
    }

    // Alloy says no, says that it is busy, and says yes without being locked.
    void triesUntilItIsLocked()
    {
        Setup setup;
        QVERIFY(setup.open());
        setup.alloy->refusedLocks = 2;
        setup.lock();
        QTRY_COMPARE(setup.alloy->lockTries, 3);
        setup.alloy->answerLocks(ALLOY_SETTINGS_CONFLICT, ALLOY_PROFILE_TRANSITION);
        QTRY_COMPARE(setup.alloy->lockTries, 4);
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_UNLOCKED);
        QTRY_COMPARE(setup.alloy->lockTries, 5);
        QVERIFY(setup.lockAnswers.isEmpty());
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(setup.lockAnswers, QList<bool>{true});
    }

    void lockThatIsNeverConfirmed()
    {
        ProfileTimes times;
        times.lockPatience = 100ms;
        Setup setup(times);
        QVERIFY(setup.open());
        setup.lock();
        QTRY_COMPARE(setup.lockAnswers, QList<bool>{false});
        QVERIFY(!setup.profile.isLocked());
        QVERIFY(!setup.profile.context());

        setup.lock();
        QTRY_VERIFY(setup.alloy->lockTries >= 2);
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(setup.lockAnswers, QList<bool>({false, true}));
        QVERIFY(setup.profile.isLocked());
    }

    // On a slow disk, for example. Nobody has to ask again to hear that it is locked.
    void lockThatIsConfirmedLate()
    {
        ProfileTimes times;
        times.lockPatience = 100ms;
        Setup setup(times);
        QVERIFY(setup.open());
        QSignalSpy byItself(&setup.profile, &EncryptedProfile::lockedByItself);
        setup.lock();
        QTRY_COMPARE(setup.lockAnswers, QList<bool>{false});
        QCOMPARE(byItself.size(), 0);
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QVERIFY(setup.profile.isLocked());
        QCOMPARE(byItself.size(), 1);
        QCOMPARE(byItself.first().first().value<LockReason>(), LockReason::None);

        // Not after a lock that went well.
        setup.answers.clear();
        setup.contexts.clear();
        QVERIFY(setup.open());
        setup.lock();
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(setup.lockAnswers, QList<bool>({false, true}));
        QCOMPARE(byItself.size(), 1);
    }

    void lockWinsOverUnlocking_data()
    {
        QTest::addColumn<bool>("unlockWorks");
        QTest::newRow("unlocked all the same") << true;
        QTest::newRow("refused") << false;
    }

    // Alloy may say that it is locked while the unlock is still going on.
    void lockWinsOverUnlocking()
    {
        QFETCH(bool, unlockWorks);
        Setup setup;
        // It has to be known from before, to be told to lock while it is unlocked.
        QVERIFY(setup.open());
        QVERIFY(setup.alloy->unlockStarted.tryAcquire(1));
        setup.lock();
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(setup.lockAnswers, QList<bool>{true});
        setup.lockAnswers.clear();
        setup.answers.clear();
        setup.contexts.clear();

        setup.alloy->waitsWhileUnlocking = true;
        const auto releaseUnlock =
                qScopeGuard([alloy = setup.alloy] { alloy->mayUnlock.release(); });
        setup.alloy->unlockWorks = unlockWorks;
        setup.unlock();
        QVERIFY(setup.alloy->unlockStarted.tryAcquire(1, 5000));
        setup.lock();
        QCOMPARE(setup.alloy->waitingLocks.size(), size_t(1));
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTest::qWait(100);
        QVERIFY(setup.lockAnswers.isEmpty());

        setup.alloy->mayUnlock.release();
        QTRY_COMPARE(setup.answers, QList<bool>{false});
        QTRY_VERIFY(!setup.alloy->waitingLocks.empty());
        QVERIFY(setup.lockAnswers.isEmpty());
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(setup.lockAnswers, QList<bool>{true});
        QCOMPARE(setup.contexts.size(), size_t(0));
        QCOMPARE(setup.alloy->state.load(), ALLOY_PROFILE_LOCKED);
    }

    // The worker did not get to the password yet.
    void lockBeforeTheWorkerBegins()
    {
        Setup setup;
        QVERIFY(setup.open());
        setup.lock();
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(setup.lockAnswers, QList<bool>{true});
        setup.lockAnswers.clear();
        setup.answers.clear();
        const int unlocks = setup.alloy->unlocks;

        QSemaphore mayBegin;
        const auto releaseWorker = qScopeGuard([&] {
            mayBegin.release();
            setup.workers.waitForDone();
        });
        setup.workers.setMaxThreadCount(1);
        setup.workers.start([&] { mayBegin.acquire(); });
        setup.unlock();
        setup.lock();
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTest::qWait(100);
        QVERIFY(setup.lockAnswers.isEmpty());
        mayBegin.release();
        QTRY_COMPARE(setup.answers, QList<bool>{false});
        QCOMPARE(setup.alloy->unlocks.load(), unlocks);
        QTRY_VERIFY(!setup.alloy->waitingLocks.empty());
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(setup.lockAnswers, QList<bool>{true});
    }

    void lockWhileTheContextIsMade_data()
    {
        QTest::addColumn<bool>("creating");
        QTest::newRow("creating") << true;
        QTest::newRow("unlocking") << false;
    }

    void lockWhileTheContextIsMade()
    {
        QFETCH(bool, creating);
        Setup setup;
        if (creating)
            setup.create();
        else
            setup.unlock();
        QVERIFY(setup.waitForContext());
        setup.lock();
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(setup.lockAnswers, QList<bool>{true});

        // The next unlock is on its way when the old context comes.
        const AlloyCalls::ContextReady late = setup.contexts.back();
        setup.contexts.clear();
        QList<bool> next;
        QString text = u"right"_s;
        setup.profile.unlock(Password::take(text), [&](bool ok) { next << ok; });
        late(true, nullptr);
        QCOMPARE(setup.answers, QList<bool>{creating});
        QVERIFY(!setup.profile.context());
        QVERIFY(setup.waitForContext());
        setup.giveContext();
        QCOMPARE(next, QList<bool>{true});
        QVERIFY(setup.profile.context());
    }

    void alloyLocksByItself_data()
    {
        QTest::addColumn<int>("alloyReason");
        QTest::addColumn<LockReason>("reason");
        QTest::newRow("idle") << int(ALLOY_LOCK_IDLE) << LockReason::Idle;
        QTest::newRow("sleep") << int(ALLOY_LOCK_SLEEP) << LockReason::Sleep;
        QTest::newRow("screen") << int(ALLOY_LOCK_SCREEN) << LockReason::ScreenLock;
        QTest::newRow("user") << int(ALLOY_LOCK_USER_SWITCH) << LockReason::UserSwitch;
        QTest::newRow("closing") << int(ALLOY_LOCK_BROWSER_CLOSE) << LockReason::Closing;
        QTest::newRow("nobody asked") << int(ALLOY_LOCK_EXPLICIT) << LockReason::Trouble;
    }

    void alloyLocksByItself()
    {
        QFETCH(int, alloyReason);
        QFETCH(LockReason, reason);
        Setup setup;
        QVERIFY(setup.open());
        QSignalSpy byItself(&setup.profile, &EncryptedProfile::lockedByItself);
        QSignalSpy lost(&setup.profile, &EncryptedProfile::changesLost);
        setup.alloy->state = ALLOY_PROFILE_LOCKED;
        setup.alloy->handler->OnLocked(alloy_profile_lock_reason_t(alloyReason), ALLOY_SETTINGS_OK);
        QCOMPARE(byItself.size(), 1);
        QCOMPARE(byItself.first().first().value<LockReason>(), reason);
        QCOMPARE(lost.size(), 0);
        QVERIFY(!setup.profile.context());
        QVERIFY(setup.profile.isLocked());
        setup.lock();
        QTRY_COMPARE(setup.lockAnswers, QList<bool>{true});
        QCOMPARE(setup.alloy->lockTries, 0);
    }

    void alloyFailsToWriteWhenLocking()
    {
        Setup setup;
        QVERIFY(setup.open());
        QSignalSpy lost(&setup.profile, &EncryptedProfile::changesLost);
        setup.alloy->state = ALLOY_PROFILE_ERROR;
        setup.alloy->handler->OnLocked(ALLOY_LOCK_EXPLICIT, ALLOY_SETTINGS_IO);
        QCOMPARE(lost.size(), 1);
        QVERIFY(!setup.profile.isLocked());
        QCOMPARE(setup.alloy->lockTries, 1);
        setup.lock();
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(setup.lockAnswers, QList<bool>{true});
    }

    void askedLockThatLosesChanges()
    {
        Setup setup;
        QVERIFY(setup.open());
        QSignalSpy lost(&setup.profile, &EncryptedProfile::changesLost);
        setup.lock();
        setup.alloy->answerLocks(ALLOY_SETTINGS_IO, ALLOY_PROFILE_LOCKED);
        QCOMPARE(lost.size(), 1);
        QVERIFY(setup.lockAnswers.isEmpty());
        QTRY_VERIFY(!setup.alloy->waitingLocks.empty());
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(setup.lockAnswers, QList<bool>{true});
    }

    void cookiesAreSavedSoonAfterAPageHasChanged()
    {
        ProfileTimes times;
        times.cookiesUnsaved = 20ms;
        Setup setup(times);
        QVERIFY(setup.open());
        const QPointer<BrowsingContext> context = setup.profile.context();
        QCOMPARE(setup.flushTries, 0);
        // Once for all that happens until then.
        context->notePageChange();
        context->notePageChange();
        QCOMPARE(setup.flushTries, 0);
        QTRY_COMPARE(setup.flushTries, 1);
        QVERIFY(!setup.retiredWhenFlushed);
        context->notePageChange();
        QTRY_COMPARE(setup.flushTries, 2);
        // Now, and then not again.
        context->notePageChange();
        setup.profile.saveCookies();
        QCOMPARE(setup.flushTries, 3);
        QTest::qWait(100);
        QCOMPARE(setup.flushTries, 3);
    }

    void lockedProfileSavesNoCookiesByItself()
    {
        ProfileTimes times;
        times.cookiesUnsaved = 0ms;
        Setup setup(times);
        setup.profile.saveCookies();
        QVERIFY(setup.open());
        const QPointer<BrowsingContext> context = setup.profile.context();
        context->notePageChange();
        setup.lock();
        if (context)
            context->notePageChange();
        setup.profile.saveCookies();
        QTest::qWait(50);
        QCOMPARE(setup.flushTries, 0);
    }

    void lockingIsNotCalledFailedWhileAlloyStillTries()
    {
        QVERIFY(ProfileTimes().lockPatience > 30s);
    }

    void changeOfSeveralParts_data()
    {
        QTest::addColumn<QString>("fails");
        QTest::addColumn<Change>("change");
        QTest::addColumn<QString>("done");
        QTest::newRow("works") << QString() << Change::Made << u"A B C"_s;
        // What didn't work is undone, too: some of it may have.
        QTest::newRow("first fails") << u"A"_s << Change::Undone << u"A a"_s;
        QTest::newRow("last fails") << u"C"_s << Change::Undone << u"A B C c b a"_s;
        QTest::newRow("undoing fails") << u"C c"_s << Change::Broken << u"A B C c b a"_s;
        QTest::newRow("undoing the first fails") << u"B a"_s << Change::Broken << u"A B b a"_s;
    }
    void changeOfSeveralParts()
    {
        QFETCH(QString, fails);
        QStringList done;
        const auto step = [&](const QString &name) {
            return [&, name] {
                done << name;
                return !fails.split(u' ').contains(name);
            };
        };
        QTEST(makeChange({{step(u"A"_s), step(u"a"_s)},
                          {step(u"B"_s), step(u"b"_s)},
                          {step(u"C"_s), step(u"c"_s)}}),
              "change");
        QTEST(done.join(u' '), "done");
    }

    void knowsWhatIsDamaged()
    {
        Setup setup;
        QVERIFY(setup.open());
        const auto &asked = setup.profile.context()->native().damageAsked;
        QVERIFY(asked);
        QList<bool> answers;
        const auto ask = [&] {
            asked(QUrl(u"https://a.example/"_s), [&](bool isDamaged) { answers << isDamaged; });
        };
        setup.alloy->holdListings = true;
        for (const auto result :
             {ALLOY_SETTINGS_INTEGRITY, ALLOY_SETTINGS_OK, ALLOY_SETTINGS_CANCELLED}) {
            ask();
            setup.alloy->answerListings(result);
        }
        QCOMPARE(answers, QList<bool>({true, false, false}));
        setup.alloy->acceptListings = false;
        ask();
        QCOMPARE(answers.size(), 4);
        QVERIFY(!answers.last());
    }

    void lockedProfileHasNoSettings()
    {
        Setup setup;
        QVERIFY(!setup.profile.settings());
        QVERIFY(!setup.profile.setSettings({}));
        setup.profile.noteActivity();
        QCOMPARE(setup.alloy->activities, 0);
    }

    void releases()
    {
        Setup setup;
        QVERIFY(setup.open());
        setup.lock();
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_VERIFY(setup.profile.isLocked());
        QVERIFY(!setup.alloy->HasOneRef());
        setup.profile.release();
        setup.workers.waitForDone();
        QVERIFY(!setup.alloy->handler);
        QVERIFY(setup.alloy->HasOneRef());
    }

    void changesThePassword_data()
    {
        QTest::addColumn<PasswordChange>("result");
        QTest::newRow("done") << PasswordChange::Done;
        QTest::newRow("wrong password") << PasswordChange::WrongPassword;
        QTest::newRow("failed") << PasswordChange::Failed;
    }

    void changesThePassword()
    {
        QFETCH(PasswordChange, result);
        Setup setup;
        QVERIFY(setup.open());
        const QPointer<BrowsingContext> context = setup.profile.context();
        Password current = passwordOf(u"right"_s);
        Password next = passwordOf(u"new"_s);
        const std::pair memory{current.text().utf16(), next.text().utf16()};
        setup.changeEndsWith = result;
        setup.profile.changePassword(std::move(current), std::move(next),
                                     [&](PasswordChange change) { setup.changes << change; });
        QVERIFY(setup.changeStarted.tryAcquire(1, 10000));
        // The engine gets them where they are, and nobody waits for it here.
        QVERIFY(setup.changed);
        QCOMPARE(setup.passwords, memory);
        QCOMPARE(setup.texts, QStringList({u"right"_s, u"new"_s}));
        QVERIFY(setup.changeThread != thread());
        QVERIFY(setup.changes.isEmpty());
        setup.mayChange.release();
        QTRY_COMPARE(setup.changes, QList<PasswordChange>{result});
        // It goes on with its pages.
        QVERIFY(context);
        QCOMPARE(setup.profile.context(), context.data());
        QVERIFY(setup.profile.unlocked());
        QCOMPARE(setup.alloy->activities, 0);
        QCOMPARE(setup.alloy->lockTries, 0);
    }

    void lockedWhenItNeedsANewUnlock_data()
    {
        QTest::addColumn<PasswordChange>("result");
        QTest::addColumn<int>("state");
        QTest::newRow("unknown") << PasswordChange::Unknown << int(ALLOY_PROFILE_ERROR);
        QTest::newRow("unknown, and Alloy doesn't say more")
                << PasswordChange::Unknown << int(ALLOY_PROFILE_UNLOCKED);
        QTest::newRow("failed") << PasswordChange::Failed << int(ALLOY_PROFILE_ERROR);
    }

    void lockedWhenItNeedsANewUnlock()
    {
        QFETCH(PasswordChange, result);
        QFETCH(int, state);
        Setup setup;
        QVERIFY(setup.open());
        QStringList events;
        connect(&setup.profile, &EncryptedProfile::lockedByItself, this, [&](LockReason reason) {
            QCOMPARE(reason, LockReason::Trouble);
            QVERIFY(!setup.profile.context());
            events << u"locked"_s;
        });
        setup.changeEndsWith = result;
        setup.profile.changePassword(passwordOf(u"right"_s), passwordOf(u"new"_s),
                                     [&](PasswordChange change) {
                                         QCOMPARE(change, result);
                                         events << u"answer"_s;
                                     });
        QVERIFY(setup.changeStarted.tryAcquire(1, 10000));
        setup.alloy->state = alloy_profile_state_t(state);
        setup.mayChange.release();
        // The lock page says what counts, so it has to be there when that is known.
        QTRY_COMPARE(events, QStringList({u"locked"_s, u"answer"_s}));
        QVERIFY(!setup.profile.isLocked());
        QCOMPARE(setup.alloy->lockTries, 1);
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_VERIFY(setup.profile.isLocked());
        // And then it is as good as before.
        setup.contexts.clear();
        setup.answers.clear();
        QVERIFY(setup.open());
        QCOMPARE(events.size(), 2);
    }

    // The engine's own lock is known a moment later here than in the engine.
    void answersAfterAlloysOwnLock_data()
    {
        QTest::addColumn<PasswordChange>("result");
        QTest::newRow("before the change") << PasswordChange::Failed;
        QTest::newRow("after it") << PasswordChange::Done;
    }

    void answersAfterAlloysOwnLock()
    {
        QFETCH(PasswordChange, result);
        Setup setup;
        QVERIFY(setup.open());
        QSignalSpy byItself(&setup.profile, &EncryptedProfile::lockedByItself);
        setup.changeEndsWith = result;
        setup.change();
        QVERIFY(setup.changeStarted.tryAcquire(1, 10000));
        setup.alloy->state = ALLOY_PROFILE_LOCKED;
        setup.mayChange.release();
        setup.workers.waitForDone();
        QTest::qWait(50);
        QVERIFY(setup.changes.isEmpty());
        setup.alloy->handler->OnLocked(ALLOY_LOCK_SLEEP, ALLOY_SETTINGS_OK);
        QCOMPARE(byItself.size(), 1);
        QCOMPARE(byItself.first().first().value<LockReason>(), LockReason::Sleep);
        QTRY_COMPARE(setup.changes, QList<PasswordChange>{result});
        QVERIFY(setup.profile.isLocked());
        // Only once.
        setup.contexts.clear();
        setup.answers.clear();
        QVERIFY(setup.open());
        QTest::qWait(20);
        QCOMPARE(setup.changes.size(), 1);
    }

    // The lock that was asked for is enough, and its reason stays.
    void lockedWhileAChangeGoesWrong()
    {
        Setup setup;
        QVERIFY(setup.open());
        QSignalSpy byItself(&setup.profile, &EncryptedProfile::lockedByItself);
        setup.changeEndsWith = PasswordChange::Unknown;
        setup.change();
        QVERIFY(setup.changeStarted.tryAcquire(1, 10000));
        setup.lock();
        setup.alloy->state = ALLOY_PROFILE_ERROR;
        setup.mayChange.release();
        QTRY_COMPARE(setup.changes, QList<PasswordChange>{PasswordChange::Unknown});
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(setup.lockAnswers, QList<bool>{true});
        QCOMPARE(byItself.size(), 0);
    }

    void changesOneAtATime()
    {
        Setup setup;
        setup.change();
        QTRY_COMPARE(setup.changes, QList<PasswordChange>{PasswordChange::Failed});
        QVERIFY(setup.open());
        setup.change();
        QVERIFY(setup.changeStarted.tryAcquire(1, 10000));
        setup.change();
        QTRY_COMPARE(setup.changes.size(), 2);
        QCOMPARE(setup.changes.last(), PasswordChange::Failed);
        setup.mayChange.release();
        QTRY_COMPARE(setup.changes.size(), 3);
        QCOMPARE(setup.changes.last(), PasswordChange::Done);
        QCOMPARE(setup.changeStarted.available(), 0);
    }

    void engineThatCannotChangePasswords()
    {
        Setup setup({}, false);
        QVERIFY(setup.open());
        setup.change();
        QTRY_COMPARE(setup.changes, QList<PasswordChange>{PasswordChange::Failed});
        QVERIFY(setup.profile.unlocked());
    }

    void engineSaysHowTheChangeEnded_data()
    {
        QTest::addColumn<int>("result");
        QTest::addColumn<PasswordChange>("change");
        QTest::newRow("changed") << int(ALLOY_PASSWORD_CHANGED) << PasswordChange::Done;
        QTest::newRow("wrong") << int(ALLOY_PASSWORD_WRONG) << PasswordChange::WrongPassword;
        QTest::newRow("locked") << int(ALLOY_PASSWORD_LOCKED) << PasswordChange::Failed;
        QTest::newRow("failed") << int(ALLOY_PASSWORD_FAILED) << PasswordChange::Failed;
        QTest::newRow("uncertain") << int(ALLOY_PASSWORD_UNCERTAIN) << PasswordChange::Unknown;
        // Nobody can say what counts after something that isn't known here.
        QTest::newRow("a new one") << 99 << PasswordChange::Unknown;
    }

    void engineSaysHowTheChangeEnded()
    {
        QFETCH(int, result);
        QFETCH(PasswordChange, change);
        CefRefPtr<FakeAlloyProfile> alloy = new FakeAlloyProfile;
        alloy->changeResult = alloy_password_result_t(result);
        QCOMPARE(AlloyCalls::real().changePassword(alloy, "right", "new"), change);
        QCOMPARE(alloy->changedFrom, "right");
        QCOMPARE(alloy->changedTo, "new");
    }

    // Asked for or not: it only counts as locked when nobody writes any more.
    void lockedWhileThePasswordChanges_data()
    {
        QTest::addColumn<QString>("how");
        for (const char *how : {"asked", "gracefully", "by Alloy"})
            QTest::newRow(how) << QString::fromLatin1(how);
    }

    void lockedWhileThePasswordChanges()
    {
        QFETCH(QString, how);
        Setup setup;
        QVERIFY(setup.open());
        setup.acceptsFlush = false;
        setup.change();
        QVERIFY(setup.changeStarted.tryAcquire(1, 10000));
        if (how == u"by Alloy") {
            setup.alloy->state = ALLOY_PROFILE_LOCKED;
            setup.alloy->handler->OnLocked(ALLOY_LOCK_SLEEP, ALLOY_SETTINGS_OK);
            setup.lock();
        } else if (how == u"gracefully") {
            setup.profile.lockGracefully([&](bool ok) { setup.lockAnswers << ok; });
        } else {
            setup.lock();
        }
        // Nothing of it is shown any more, from the first moment.
        QVERIFY(!setup.profile.context());
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTest::qWait(60);
        QVERIFY(!setup.profile.isLocked());
        QVERIFY(setup.lockAnswers.isEmpty());

        setup.mayChange.release();
        QTRY_COMPARE(setup.changes, QList<PasswordChange>{PasswordChange::Done});
        QTRY_VERIFY(!setup.alloy->waitingLocks.empty());
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(setup.lockAnswers, QList<bool>{true});
        QVERIFY(setup.profile.isLocked());
        QCOMPARE(setup.changes.size(), 1);
    }

    void lockedBeforeTheChangeBegins()
    {
        Setup setup;
        QVERIFY(setup.open());
        QSemaphore mayBegin;
        const auto releaseWorker = qScopeGuard([&] {
            mayBegin.release();
            setup.workers.waitForDone();
        });
        setup.workers.setMaxThreadCount(1);
        setup.workers.start([&] { mayBegin.acquire(); });
        setup.change();
        setup.lock();
        mayBegin.release();
        QTRY_COMPARE(setup.changes, QList<PasswordChange>{PasswordChange::Failed});
        QCOMPARE(setup.changeStarted.available(), 0);
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_VERIFY(setup.profile.isLocked());
    }

    // The folder goes last, or Alloy would write to it again when it lets go.
    void removes()
    {
        Setup setup;
        QVERIFY(QDir().mkpath(setup.folder() + u"/records"_s));
        QVERIFY(setup.open());
        QList<bool> removed;
        const auto remove = [&] { setup.profile.remove([&](bool ok) { removed << ok; }); };
        remove();
        QTRY_COMPARE(removed, QList<bool>{false});
        QVERIFY(QDir(setup.folder()).exists());

        setup.lock();
        setup.alloy->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_VERIFY(setup.profile.isLocked());
        remove();
        QTRY_COMPARE(removed, QList<bool>({false, true}));
        QVERIFY(!QDir(setup.folder()).exists());
        QVERIFY(!setup.alloy->handler);
        QVERIFY(setup.alloy->HasOneRef());
        // Nothing is there any more, and that is what was asked for.
        remove();
        QTRY_COMPARE(removed.size(), 3);
        QVERIFY(removed.last());
    }
};

QTEST_GUILESS_MAIN(TestEncryptedProfile)
#include "tst_encryptedprofile.moc"
