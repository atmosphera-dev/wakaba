// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fakeprofilebackend.h"
#include "profilesession.h"

#include <QMetaEnum>
#include <QSignalSpy>
#include <QTest>

#include <memory>

using namespace wakaba;
using namespace Qt::StringLiterals;

using State = ProfileSession::State;
using Reason = ProfileSession::LockReason;
using Kind = FakeProfileBackend::Kind;

class TestProfileSession : public QObject
{
    Q_OBJECT

public:
    // Every situation a session can be in.
    enum class Situation {
        New,
        Creating,
        Unlocking,
        Unlocked,
        Refused,
        Locking,
        LockingWhileCreating,
        LockingWhileUnlocking,
        LockFailed,
        LockedAgain,
    };
    Q_ENUM(Situation)

    enum class Request { Create, Unlock, Lock };
    Q_ENUM(Request)

private:
    const QString m_folder = u"/profiles/one"_s;
    std::unique_ptr<FakeProfileBackend> m_backend;
    std::unique_ptr<ProfileSession> m_session;

    void enter(Situation situation)
    {
        switch (situation) {
        case Situation::New:
            break;
        case Situation::Creating:
            m_session->create(rightPassword());
            break;
        case Situation::Unlocking:
            m_session->unlock(rightPassword());
            break;
        case Situation::Unlocked:
            enter(Situation::Unlocking);
            m_backend->answer(true);
            break;
        case Situation::Refused:
            enter(Situation::Unlocking);
            m_backend->answer(false);
            break;
        case Situation::Locking:
            enter(Situation::Unlocked);
            m_session->lock(Reason::Idle);
            break;
        case Situation::LockingWhileCreating:
            enter(Situation::Creating);
            m_session->lock(Reason::Idle);
            break;
        case Situation::LockingWhileUnlocking:
            enter(Situation::Unlocking);
            m_session->lock(Reason::Idle);
            break;
        case Situation::LockFailed:
            enter(Situation::Locking);
            m_backend->answer(false);
            break;
        case Situation::LockedAgain:
            enter(Situation::Locking);
            m_backend->answer(true);
            break;
        }
    }

    template <typename Enum>
    static const char *nameOf(Enum value)
    {
        return QMetaEnum::fromType<Enum>().valueToKey(int(value));
    }

    bool make(Request request)
    {
        switch (request) {
        case Request::Create:
            return m_session->create(rightPassword());
        case Request::Unlock:
            return m_session->unlock(rightPassword());
        case Request::Lock:
            return m_session->lock(Reason::Kid);
        }
        return false;
    }

private slots:
    void gracefulAndSafetyDispatch_data()
    {
        QTest::addColumn<Reason>("reason");
        QTest::addColumn<bool>("graceful");
        QTest::newRow("kid") << Reason::Kid << true;
        QTest::newRow("closing") << Reason::Closing << true;
        QTest::newRow("idle") << Reason::Idle << false;
        QTest::newRow("sleep") << Reason::Sleep << false;
        QTest::newRow("screen") << Reason::ScreenLock << false;
        QTest::newRow("switch") << Reason::UserSwitch << false;
        QTest::newRow("trouble") << Reason::Trouble << false;
    }

    void gracefulAndSafetyDispatch()
    {
        QFETCH(Reason, reason);
        QFETCH(bool, graceful);
        enter(Situation::Unlocked);
        bool notifiedBeforeBackend = false;
        connect(m_session.get(), &ProfileSession::stateChanged, this, [&] {
            if (m_session->state() == State::Locking)
                notifiedBeforeBackend = m_backend->requests.size() == 1;
        });
        QVERIFY(m_session->lock(reason));
        QVERIFY(notifiedBeforeBackend);
        QCOMPARE(m_backend->gracefulLocks, graceful ? 1 : 0);
    }

    void safetySupersedesGracefulWaitAndIgnoresOldReply()
    {
        enter(Situation::Unlocked);
        QSignalSpy finished(m_session.get(), &ProfileSession::lockFinished);
        QVERIFY(m_session->lock(Reason::Kid));
        const auto oldAnswer = m_backend->requests.last().answer;
        QVERIFY(m_session->lock(Reason::Sleep));
        QCOMPARE(m_session->lockReason(), Reason::Sleep);
        QCOMPARE(m_backend->gracefulLocks, 1);
        const auto safetyAnswer = m_backend->requests.last().answer;
        oldAnswer(true);
        QCOMPARE(m_session->state(), State::Locking);
        QCOMPARE(finished.size(), 0);
        safetyAnswer(true);
        QCOMPARE(m_session->state(), State::Locked);
        QCOMPARE(finished.size(), 1);
    }

    void reentrantSafetyRetirementPreventsTheGracefulBackendCall()
    {
        enter(Situation::Unlocked);
        connect(m_session.get(), &ProfileSession::stateChanged, this, [&] {
            if (m_session->state() == State::Locking && m_session->lockReason() == Reason::Kid)
                m_session->lock(Reason::ScreenLock);
        });
        QVERIFY(m_session->lock(Reason::Kid));
        QCOMPARE(m_backend->gracefulLocks, 0);
        QCOMPARE(m_backend->kinds(), QList<Kind>({Kind::Unlock, Kind::Lock}));
        QCOMPARE(m_session->lockReason(), Reason::ScreenLock);
    }

    void safetyAlsoSupersedesAGracefulRetryOfAnEarlierSafetyLock()
    {
        enter(Situation::LockFailed);
        QCOMPARE(m_session->lockReason(), Reason::Idle);
        QVERIFY(m_session->lock(Reason::Kid));
        QCOMPARE(m_backend->gracefulLocks, 1);
        QVERIFY(m_session->lock(Reason::ScreenLock));
        QCOMPARE(m_session->lockReason(), Reason::ScreenLock);
        QCOMPARE(m_backend->requests.size(), 4);
    }

    void init()
    {
        m_session.reset();
        m_backend = std::make_unique<FakeProfileBackend>();
        m_session = std::make_unique<ProfileSession>(m_folder, *m_backend);
    }

    void startsLocked()
    {
        QCOMPARE(m_session->state(), State::Locked);
        QCOMPARE(m_session->lockReason(), Reason::None);
        QVERIFY(m_backend->requests.isEmpty());
    }

    void unlocksAndLocks()
    {
        QSignalSpy changed(m_session.get(), &ProfileSession::stateChanged);
        QSignalSpy refused(m_session.get(), &ProfileSession::unlockRefused);

        QVERIFY(m_session->unlock(rightPassword()));
        QCOMPARE(m_session->state(), State::Unlocking);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(m_backend->requests.last().folder, m_folder);
        QVERIFY(m_backend->requests.last().hasRightPassword);
        m_backend->answer(true);
        QCOMPARE(m_session->state(), State::Unlocked);
        QCOMPARE(changed.count(), 2);

        QVERIFY(m_session->lock(Reason::Kid));
        QCOMPARE(m_session->state(), State::Locking);
        QCOMPARE(changed.count(), 3);
        QCOMPARE(m_backend->requests.last().folder, m_folder);
        m_backend->answer(true);
        QCOMPARE(m_session->state(), State::Locked);
        QCOMPARE(changed.count(), 4);
        QCOMPARE(m_backend->kinds(), QList<Kind>({Kind::Unlock, Kind::Lock}));
        QCOMPARE(refused.count(), 0);
    }

    void refusedUnlock()
    {
        QSignalSpy refused(m_session.get(), &ProfileSession::unlockRefused);
        QVERIFY(m_session->unlock(passwordOf(u"wrong"_s)));
        QVERIFY(!m_backend->requests.last().hasRightPassword);
        m_backend->answer(false);
        QCOMPARE(m_session->state(), State::Locked);
        QCOMPARE(refused.count(), 1);
        QVERIFY(m_session->unlock(rightPassword()));
        m_backend->answer(true);
        QCOMPARE(m_session->state(), State::Unlocked);
        QCOMPARE(refused.count(), 1);
    }

    void creating_data()
    {
        QTest::addColumn<bool>("ok");
        QTest::addColumn<bool>("lockedMeanwhile");
        QTest::addColumn<State>("state");
        QTest::newRow("created") << true << false << State::Unlocked;
        QTest::newRow("refused") << false << false << State::Locked;
        QTest::newRow("created and locked") << true << true << State::Locking;
        QTest::newRow("refused and locked") << false << true << State::Locking;
    }

    // Whether the profile exists is said in any case.
    void creating()
    {
        QFETCH(bool, ok);
        QFETCH(bool, lockedMeanwhile);
        QFETCH(State, state);
        QList<bool> told;
        State whenTold = State::Unlocking;
        QVERIFY(m_session->create(rightPassword(), [&](bool created) {
            told.append(created);
            whenTold = m_session->state();
        }));
        QCOMPARE(m_session->state(), State::Unlocking);
        QCOMPARE(m_backend->requests.last().kind, Kind::Create);
        QVERIFY(m_backend->requests.last().hasRightPassword);
        if (lockedMeanwhile)
            m_session->lock(Reason::Sleep);
        QVERIFY(told.isEmpty());

        m_backend->makesFolders = false;
        m_backend->answer(ok);
        QCOMPARE(told, QList<bool>({ok}));
        QCOMPARE(whenTold, state);
        QCOMPARE(m_session->state(), state);
        if (lockedMeanwhile) {
            m_backend->answer(true);
            QCOMPARE(m_session->state(), State::Locked);
        }
    }

    void passwordOnlyChangesWhileUnlocked_data()
    {
        QTest::addColumn<Situation>("situation");
        const QMetaEnum all = QMetaEnum::fromType<Situation>();
        for (int i = 0; i < all.keyCount(); ++i)
            QTest::newRow(all.key(i)) << Situation(all.value(i));
    }

    void passwordOnlyChangesWhileUnlocked()
    {
        QFETCH(Situation, situation);
        enter(situation);
        const State before = m_session->state();
        const qsizetype sent = m_backend->requests.size();
        const bool isPossible = situation == Situation::Unlocked;
        int told = 0;
        const auto count = [&](PasswordChange) { ++told; };
        QVERIFY(!m_session->changePassword({}, rightPassword(), count));
        QVERIFY(!m_session->changePassword(rightPassword(), {}, count));
        QCOMPARE(m_session->changePassword(rightPassword(), passwordOf(u"new"_s), count),
                 isPossible);
        QCOMPARE(m_session->isChangingPassword(), isPossible);
        QCOMPARE(m_backend->requests.size(), sent + (isPossible ? 1 : 0));
        QCOMPARE(m_session->state(), before);
        QCOMPARE(told, 0);
    }

    void passwordChanges_data()
    {
        QTest::addColumn<PasswordChange>("result");
        QTest::newRow("done") << PasswordChange::Done;
        QTest::newRow("wrong password") << PasswordChange::WrongPassword;
        QTest::newRow("failed") << PasswordChange::Failed;
        QTest::newRow("unknown") << PasswordChange::Unknown;
    }

    void passwordChanges()
    {
        QFETCH(PasswordChange, result);
        enter(Situation::Unlocked);
        QSignalSpy state(m_session.get(), &ProfileSession::stateChanged);
        QSignalSpy changing(m_session.get(), &ProfileSession::changingPasswordChanged);
        QList<PasswordChange> told;
        const auto tell = [&](PasswordChange change) {
            QVERIFY(!m_session->isChangingPassword());
            told << change;
        };
        QVERIFY(m_session->changePassword(rightPassword(), passwordOf(u"new"_s), tell));
        QCOMPARE(m_backend->requests.last().kind, Kind::ChangePassword);
        QCOMPARE(m_backend->requests.last().folder, m_folder);
        QVERIFY(m_backend->requests.last().hasRightPassword);
        // One after the other.
        QVERIFY(!m_session->changePassword(rightPassword(), passwordOf(u"other"_s), tell));
        QCOMPARE(changing.size(), 1);
        m_backend->answer(result);
        QCOMPARE(told, QList<PasswordChange>{result});
        QCOMPARE(changing.size(), 2);
        // It stays unlocked, whatever came out of it.
        QCOMPARE(m_session->state(), State::Unlocked);
        QCOMPARE(state.size(), 0);
        QVERIFY(m_session->changePassword(rightPassword(), passwordOf(u"new"_s), tell));
        m_backend->answer(result);
        QCOMPARE(told.size(), 2);
    }

    // The lock begins at once. What counts is still said.
    void lockedWhileThePasswordChanges()
    {
        enter(Situation::Unlocked);
        QList<PasswordChange> told;
        QVERIFY(m_session->changePassword(rightPassword(), passwordOf(u"new"_s),
                                          [&](PasswordChange change) { told << change; }));
        QVERIFY(m_session->lock(Reason::Sleep));
        QCOMPARE(m_session->state(), State::Locking);
        QCOMPARE(m_backend->requests.last().kind, Kind::Lock);
        m_backend->answer(PasswordChange::Done);
        QCOMPARE(told, QList<PasswordChange>{PasswordChange::Done});
        QCOMPARE(m_session->state(), State::Locking);
        m_backend->answer(true);
        QCOMPARE(m_session->state(), State::Locked);
    }

    void everyRequestInEverySituation_data()
    {
        QTest::addColumn<Situation>("situation");
        QTest::addColumn<State>("before");
        QTest::addColumn<Request>("request");
        QTest::addColumn<bool>("accepted");
        QTest::addColumn<State>("after");

        struct Row
        {
            Situation situation;
            State state;
            bool canOpen;
            bool canLock;
        };
        const Row rows[] = {
                {Situation::New, State::Locked, true, false},
                {Situation::Creating, State::Unlocking, false, true},
                {Situation::Unlocking, State::Unlocking, false, true},
                {Situation::Unlocked, State::Unlocked, false, true},
                {Situation::Refused, State::Locked, true, false},
                {Situation::Locking, State::Locking, false, false},
                {Situation::LockingWhileCreating, State::Locking, false, false},
                {Situation::LockingWhileUnlocking, State::Locking, false, false},
                {Situation::LockFailed, State::Locking, false, true},
                {Situation::LockedAgain, State::Locked, true, false},
        };
        for (const Row &row : rows) {
            for (const Request request : {Request::Create, Request::Unlock, Request::Lock}) {
                const bool isLock = request == Request::Lock;
                const bool accepted = isLock ? row.canLock : row.canOpen;
                const State after = !accepted ? row.state
                        : isLock              ? State::Locking
                                              : State::Unlocking;
                QTest::addRow("%s, %s", nameOf(row.situation), nameOf(request))
                        << row.situation << row.state << request << accepted << after;
            }
        }
    }

    void everyRequestInEverySituation()
    {
        QFETCH(Situation, situation);
        QFETCH(State, before);
        QFETCH(Request, request);
        QFETCH(bool, accepted);
        QFETCH(State, after);
        enter(situation);
        QCOMPARE(m_session->state(), before);
        const Reason reasonBefore = m_session->lockReason();
        const qsizetype sent = m_backend->requests.size();
        QSignalSpy changed(m_session.get(), &ProfileSession::stateChanged);

        QCOMPARE(make(request), accepted);
        QCOMPARE(m_session->state(), after);
        QCOMPARE(m_backend->requests.size(), sent + (accepted ? 1 : 0));
        QCOMPARE(changed.count(), before == after ? 0 : 1);
        const bool isNewLock = accepted && request == Request::Lock && before != State::Locking;
        QCOMPARE(m_session->lockReason(), isNewLock ? Reason::Kid : reasonBefore);
    }

    // In every situation, all answers there were so far come a second time, and those
    // to requests that a lock has overtaken come for the first time.
    void lateAnswersInEverySituation_data()
    {
        QTest::addColumn<Situation>("situation");
        QTest::addColumn<bool>("ok");
        const QMetaEnum situations = QMetaEnum::fromType<Situation>();
        for (int i = 0; i < situations.keyCount(); ++i) {
            for (const bool ok : {true, false}) {
                QTest::addRow("%s, %s", situations.key(i), ok ? "yes" : "no")
                        << Situation(situations.value(i)) << ok;
            }
        }
    }

    void lateAnswersInEverySituation()
    {
        QFETCH(Situation, situation);
        QFETCH(bool, ok);
        enter(situation);
        const State state = m_session->state();
        const Reason reason = m_session->lockReason();
        const bool isWaiting = m_backend->waiting() > 0;
        QSignalSpy changed(m_session.get(), &ProfileSession::stateChanged);
        QSignalSpy refused(m_session.get(), &ProfileSession::unlockRefused);
        QSignalSpy lockFailed(m_session.get(), &ProfileSession::lockFailed);

        const qsizetype late = m_backend->requests.size() - (isWaiting ? 1 : 0);
        for (qsizetype i = 0; i < late; ++i)
            m_backend->requests.at(i).answer(ok);
        QCOMPARE(m_session->state(), state);
        QCOMPARE(m_session->lockReason(), reason);
        QCOMPARE(changed.count() + refused.count() + lockFailed.count(), 0);

        // The answer that is still expected counts all the same.
        if (isWaiting) {
            m_backend->requests.last().answer(true);
            QCOMPARE(m_session->state(),
                     state == State::Unlocking ? State::Unlocked : State::Locked);
            QCOMPARE(changed.count(), 1);
        }
    }

    void lockWinsOverUnlocking_data()
    {
        QTest::addColumn<bool>("unlocked");
        QTest::addColumn<bool>("lockAnswersFirst");
        QTest::newRow("unlocked, then locked") << true << false;
        QTest::newRow("refused, then locked") << false << false;
        QTest::newRow("locked, then unlocked") << true << true;
        QTest::newRow("locked, then refused") << false << true;
    }

    void lockWinsOverUnlocking()
    {
        QFETCH(bool, unlocked);
        QFETCH(bool, lockAnswersFirst);
        QList<State> states;
        connect(m_session.get(), &ProfileSession::stateChanged, this,
                [&] { states.append(m_session->state()); });
        QSignalSpy refused(m_session.get(), &ProfileSession::unlockRefused);

        QVERIFY(m_session->unlock(rightPassword()));
        QVERIFY(m_session->lock(Reason::ScreenLock));
        QCOMPARE(m_backend->kinds(), QList<Kind>({Kind::Unlock, Kind::Lock}));
        const auto unlock = m_backend->requests.at(0).answer;
        const auto lock = m_backend->requests.at(1).answer;
        if (lockAnswersFirst) {
            lock(true);
            unlock(unlocked);
        } else {
            unlock(unlocked);
            QCOMPARE(m_session->state(), State::Locking);
            lock(true);
        }
        QCOMPARE(states, QList<State>({State::Unlocking, State::Locking, State::Locked}));
        QCOMPARE(m_session->lockReason(), Reason::ScreenLock);
        QCOMPARE(refused.count(), 0);

        // The old answer doesn't open the next unlock either.
        QVERIFY(m_session->unlock(passwordOf(u"wrong"_s)));
        unlock(true);
        lock(true);
        QCOMPARE(m_session->state(), State::Unlocking);
    }

    void failedLockIsNeverShownAsLocked()
    {
        enter(Situation::Unlocked);
        QSignalSpy failed(m_session.get(), &ProfileSession::lockFailed);
        QSignalSpy progress(m_session.get(), &ProfileSession::lockProgressChanged);
        QVERIFY(m_session->lock(Reason::Idle));
        QCOMPARE(m_session->lockProgress(), ProfileSession::LockProgress::Working);
        m_backend->answer(false);
        QCOMPARE(m_session->state(), State::Locking);
        QCOMPARE(m_session->lockProgress(), ProfileSession::LockProgress::Failed);
        QCOMPARE(failed.count(), 1);
        QCOMPARE(progress.count(), 1);
        QVERIFY(!m_session->unlock(rightPassword()));

        QVERIFY(m_session->lock(Reason::Kid));
        QCOMPARE(m_session->lockProgress(), ProfileSession::LockProgress::Working);
        QCOMPARE(progress.count(), 2);
        QCOMPARE(m_backend->requests.last().kind, Kind::Lock);
        m_backend->answer(true);
        QCOMPARE(m_session->state(), State::Locked);
        QCOMPARE(m_session->lockProgress(), ProfileSession::LockProgress::Done);
        QCOMPARE(m_session->lockReason(), Reason::Idle);
        QCOMPARE(failed.count(), 1);
    }

    void reasons_data()
    {
        QTest::addColumn<Reason>("reason");
        for (const Reason reason : {Reason::Kid, Reason::Idle, Reason::Sleep, Reason::ScreenLock,
                                    Reason::UserSwitch, Reason::Closing}) {
            QTest::newRow(nameOf(reason)) << reason;
        }
    }

    void reasons()
    {
        QFETCH(Reason, reason);
        enter(Situation::Unlocked);
        QCOMPARE(m_session->lockReason(), Reason::None);
        m_session->lock(reason);
        QCOMPARE(m_session->lockReason(), reason);
        // The first one stays.
        QVERIFY(!m_session->lock(Reason::Kid));
        m_backend->answer(true);
        QVERIFY(!m_session->lock(Reason::Kid));
        QCOMPARE(m_session->lockReason(), reason);

        // Also through a refused try, until it is unlocked.
        m_session->unlock(passwordOf(u"wrong"_s));
        QCOMPARE(m_session->lockReason(), reason);
        m_backend->answer(false);
        QCOMPARE(m_session->lockReason(), reason);
        m_session->unlock(rightPassword());
        QCOMPARE(m_session->lockReason(), reason);
        m_backend->answer(true);
        QCOMPARE(m_session->lockReason(), Reason::None);
    }

    // A keyboard that spells a letter in another way opens the same profile.
    void spellingDoesNotMatter()
    {
        QVERIFY(m_session->create(rightPasswordSpelledOtherwise()));
        QVERIFY(m_backend->requests.last().hasRightPassword);
        m_backend->answer(false);
        for (const bool otherwise : {true, false}) {
            QVERIFY(m_session->unlock(otherwise ? rightPasswordSpelledOtherwise()
                                                : rightPassword()));
            QVERIFY(m_backend->requests.last().hasRightPassword);
            m_backend->answer(false);
        }
    }

    void emptyPasswordIsRefused()
    {
        QVERIFY(!m_session->unlock({}));
        QVERIFY(!m_session->create({}));
        QCOMPARE(m_session->state(), State::Locked);
        QVERIFY(m_backend->requests.isEmpty());
    }

    // Also when nobody uses it.
    void passwordIsGoneFromTheCaller()
    {
        enter(Situation::Unlocked);
        Password password = rightPassword();
        QVERIFY(!m_session->unlock(std::move(password)));
        QVERIFY(password.isEmpty());
    }

    void answerAfterTheSessionIsGone()
    {
        bool isTold = false;
        QVERIFY(m_session->create(rightPassword(), [&](bool) { isTold = true; }));
        m_session.reset();
        m_backend->makesFolders = false;
        m_backend->answer(true);
        QVERIFY(!isTold);
    }

    void lockingFromWithinASignal()
    {
        connect(m_session.get(), &ProfileSession::stateChanged, this, [&] {
            if (m_session->state() == State::Unlocking)
                m_session->lock(Reason::Closing);
        });
        QVERIFY(m_session->unlock(rightPassword()));
        // The unlock was sent first.
        QCOMPARE(m_backend->kinds(), QList<Kind>({Kind::Unlock, Kind::Lock}));
        QCOMPARE(m_session->state(), State::Locking);
        m_backend->answer(true);
        m_backend->answer(true);
        QCOMPARE(m_session->state(), State::Locked);
    }
};

QTEST_GUILESS_MAIN(TestProfileSession)
#include "tst_profilesession.moc"
