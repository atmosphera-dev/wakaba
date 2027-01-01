// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fakeprofilebackend.h"
#include "profilesessions.h"
#include "removeprofile.h"
#include "testfiles.h"
#include "testpictures.h"

#include <QDir>
#include <QDirIterator>
#include <QPointer>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

using State = ProfileSession::State;
using Reason = ProfileSession::LockReason;
using Kind = FakeProfileBackend::Kind;
using CreateResult = ProfileSessions::CreateResult;
using RemoveResult = ProfileSessions::RemoveResult;

namespace {

QStringList messages;

void keepMessage(QtMsgType, const QMessageLogContext &, const QString &message)
{
    messages.append(message);
}

} // namespace

class TestProfileSessions : public QObject
{
    Q_OBJECT

private:
    // Everything that belongs together, in a directory of its own.
    struct Setup
    {
        QTemporaryDir directory;
        FakeProfileBackend backend;
        ProfileRegistry registry{directory.path()};
        ProfileSessions sessions{registry, backend};
        QSignalSpy finished{&sessions, &ProfileSessions::createFinished};

        // Creates a profile and leaves it unlocked.
        QUuid create(const QString &handle)
        {
            if (sessions.create(handle, {}, rightPassword()) != CreateResult::Created)
                qFatal("not started");
            backend.answer(true);
            return finished.last().at(1).toUuid();
        }

        State stateOf(const QUuid &id) const { return sessions.session(id)->state(); }

        CreateResult lastResult() const { return finished.last().at(0).value<CreateResult>(); }

        QStringList folders() const
        {
            return QDir(directory.filePath(u"profiles"_s))
                    .entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        }
    };

    static RegistryResult removedByOthers(const Setup &setup, const QUuid &id)
    {
        ProfileRegistry other(setup.directory.path());
        return removeProfile(other, id);
    }

private slots:
    void lockTargetsIncludeCreationBeforeItIsListed()
    {
        Setup setup;
        QVERIFY(setup.sessions.profilesToLock().isEmpty());
        QCOMPARE(setup.sessions.create(u"new"_s, {}, rightPassword()), CreateResult::Created);
        const auto targets = setup.sessions.profilesToLock();
        QCOMPARE(targets.size(), 1);
        const QUuid id = targets.first();
        QVERIFY(!setup.sessions.session(id));
        auto *creating = setup.sessions.sessionForLock(id);
        QVERIFY(creating);
        QCOMPARE(creating->state(), State::Unlocking);
        QVERIFY(creating->lock(Reason::Closing));
        setup.backend.answer(true);
        QCOMPARE(setup.sessions.sessionForLock(id), creating);
        QCOMPARE(creating->state(), State::Locking);
        QCOMPARE(setup.sessions.profilesToLock(), targets);
        setup.backend.answer(true);
        QVERIFY(setup.sessions.profilesToLock().isEmpty());
        QVERIFY(setup.sessions.allLocked());
        QCOMPARE(setup.sessions.sessionForLock(id), creating);
    }

    void everyProfileIsLockedAfterAStart()
    {
        Setup setup;
        const QUuid school = setup.create(u"school"_s);
        const QUuid home = setup.create(u"home"_s);
        QCOMPARE(setup.stateOf(school), State::Unlocked);

        FakeProfileBackend backend;
        ProfileRegistry registry(setup.directory.path());
        const ProfileSessions next(registry, backend);
        for (const QUuid &id : {school, home}) {
            QVERIFY(next.session(id));
            QCOMPARE(next.session(id)->state(), State::Locked);
            QCOMPARE(next.session(id)->lockReason(), Reason::None);
        }
        QVERIFY(next.allLocked());
        QVERIFY(backend.requests.isEmpty());
        QVERIFY(!next.session(QUuid::createUuid()));
    }

    void creates()
    {
        Setup setup;
        QSignalSpy changed(&setup.sessions, &ProfileSessions::profilesChanged);
        QCOMPARE(setup.sessions.create(u" school "_s, {}, rightPassword()), CreateResult::Created);
        QCOMPARE(setup.backend.kinds(), QList<Kind>({Kind::Create}));
        QVERIFY(setup.backend.requests.first().hasRightPassword);
        // The engine refuses a folder that exists. The one above it has to be there.
        const QString folder = setup.backend.requests.first().folder;
        QVERIFY(!QFileInfo::exists(folder));
        QVERIFY(QFileInfo(QFileInfo(folder).path()).isDir());
        // Nothing is listed before there is something.
        QVERIFY(setup.registry.profiles().isEmpty());
        QCOMPARE(setup.finished.count(), 0);
        QVERIFY(!setup.sessions.allLocked());

        setup.backend.answer(true);
        QCOMPARE(setup.finished.count(), 1);
        QCOMPARE(setup.lastResult(), CreateResult::Created);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(setup.registry.profiles().size(), 1);
        const Profile profile = setup.registry.profiles().first();
        QCOMPARE(setup.finished.last().at(1).toUuid(), profile.id);
        QCOMPARE(profile.handle, u"school"_s);
        QCOMPARE(profile.folder, folder);
        QCOMPARE(setup.stateOf(profile.id), State::Unlocked);
    }

    void refusesToCreate()
    {
        Setup setup;
        setup.create(u"school"_s);
        const qsizetype sent = setup.backend.requests.size();
        const auto create = [&](const QString &handle, Password password) {
            return setup.sessions.create(handle, {}, std::move(password));
        };
        QCOMPARE(create(u"new"_s, {}), CreateResult::NoPassword);
        QCOMPARE(create(u"a\nb"_s, rightPassword()), CreateResult::InvalidHandle);
        QCOMPARE(create(u"SCHOOL"_s, rightPassword()), CreateResult::HandleTaken);
        QCOMPARE(setup.backend.requests.size(), sent);

        QCOMPARE(create(u"new"_s, rightPassword()), CreateResult::Created);
        QCOMPARE(create(u"other"_s, rightPassword()), CreateResult::Busy);
        setup.backend.answer(true);
        QCOMPARE(create(u"other"_s, rightPassword()), CreateResult::Created);
    }

    void refusedCreationLeavesNothing()
    {
        Setup setup;
        QCOMPARE(setup.sessions.create(u"school"_s, {}, rightPassword()), CreateResult::Created);
        setup.backend.answer(false);
        QCOMPARE(setup.lastResult(), CreateResult::Failed);
        QVERIFY(setup.finished.last().at(1).toUuid().isNull());
        QVERIFY(setup.registry.profiles().isEmpty());
        QVERIFY(setup.folders().isEmpty());
        QVERIFY(setup.sessions.allLocked());

        // A second answer to it doesn't finish the next one.
        QCOMPARE(setup.sessions.create(u"school"_s, {}, rightPassword()), CreateResult::Created);
        setup.backend.requests.first().answer(true);
        QCOMPARE(setup.finished.count(), 1);
        setup.backend.answer(true);
        QCOMPARE(setup.lastResult(), CreateResult::Created);
    }

    // The engine can fail after it created the folder.
    void refusedCreationIsNotListedForItsFolder()
    {
        Setup setup;
        QCOMPARE(setup.sessions.create(u"school"_s, {}, rightPassword()), CreateResult::Created);
        const QString folder = setup.backend.requests.last().folder;
        QVERIFY(QDir().mkpath(folder));
        setup.backend.answer(false);
        QCOMPARE(setup.lastResult(), CreateResult::Failed);
        QVERIFY(setup.registry.profiles().isEmpty());
        QCOMPARE(ProfileRegistry(setup.directory.path()).leftovers(), QList<QString>({folder}));
    }

    void noFolderNoProfile()
    {
        Setup setup;
        setup.backend.makesFolders = false;
        QCOMPARE(setup.sessions.create(u"school"_s, {}, rightPassword()), CreateResult::Created);
        setup.backend.answer(true);
        QCOMPARE(setup.lastResult(), CreateResult::Failed);
        QVERIFY(setup.registry.profiles().isEmpty());
        // The backend thinks that something is open.
        QCOMPARE(setup.backend.requests.last().kind, Kind::Lock);
        QVERIFY(!setup.sessions.allLocked());
        setup.backend.answer(true);
        QVERIFY(setup.sessions.allLocked());
    }

    void lockedWhileCreating()
    {
        Setup setup;
        QCOMPARE(setup.sessions.create(u"school"_s, {}, rightPassword()), CreateResult::Created);
        setup.sessions.lockAll(Reason::Sleep);
        QCOMPARE(setup.backend.kinds(), QList<Kind>({Kind::Create, Kind::Lock}));

        // The kid chose a password and the profile exists, so it is listed.
        setup.backend.answer(true);
        QCOMPARE(setup.lastResult(), CreateResult::Created);
        const QUuid id = setup.finished.last().at(1).toUuid();
        QCOMPARE(setup.stateOf(id), State::Locking);
        setup.backend.answer(true);
        QCOMPARE(setup.stateOf(id), State::Locked);
        QCOMPARE(setup.sessions.session(id)->lockReason(), Reason::Sleep);
    }

    void profileThatCannotBeListedIsLockedAgain()
    {
        Setup setup;
        const QUuid home = setup.create(u"home"_s);
        QCOMPARE(setup.sessions.create(u"school"_s, {}, rightPassword()), CreateResult::Created);
        // Somebody takes the handle in the meantime.
        QCOMPARE(setup.registry.setHandle(home, u"School"_s), RegistryResult::Done);
        setup.backend.answer(true);
        QCOMPARE(setup.lastResult(), CreateResult::NotListed);
        QVERIFY(setup.finished.last().at(1).toUuid().isNull());
        QCOMPARE(setup.registry.profiles().size(), 1);

        QCOMPARE(setup.backend.requests.last().kind, Kind::Lock);
        const QString folder = setup.backend.requests.last().folder;
        QCOMPARE(folder, setup.backend.requests.at(1).folder);
        // The first try to lock fails, and "Lock all" still knows about it.
        setup.backend.answer(false);
        setup.sessions.lockAll(Reason::Closing);
        QCOMPARE(setup.backend.waiting(), 2);
        setup.backend.answer(true);
        setup.backend.answer(true);
        QVERIFY(setup.sessions.allLocked());

        QCOMPARE(ProfileRegistry(setup.directory.path()).leftovers(), QList<QString>({folder}));
    }

    void creatingWithAnUnusableList()
    {
        QTemporaryDir directory;
        QVERIFY(writeFile(directory.filePath(u"profiles.json"_s), "hello"));
        FakeProfileBackend backend;
        ProfileRegistry registry(directory.path());
        ProfileSessions sessions(registry, backend);
        QCOMPARE(sessions.create(u"school"_s, {}, rightPassword()), CreateResult::Failed);
        QVERIFY(backend.requests.isEmpty());
    }

    void locksAllThatAreNotLocked()
    {
        Setup setup;
        const QUuid locked = setup.create(u"locked"_s);
        setup.sessions.session(locked)->lock(Reason::Kid);
        setup.backend.answer(true);
        const QUuid failed = setup.create(u"failed"_s);
        setup.sessions.session(failed)->lock(Reason::Idle);
        setup.backend.answer(false);
        const QUuid unlocking = setup.create(u"unlocking"_s);
        setup.sessions.session(unlocking)->lock(Reason::Kid);
        setup.backend.answer(true);
        setup.sessions.session(unlocking)->unlock(rightPassword());
        const QUuid unlocked = [&] {
            // Answered out of order, because one unlock is still going on.
            setup.sessions.create(u"unlocked"_s, {}, rightPassword());
            QDir().mkpath(setup.backend.requests.last().folder);
            setup.backend.requests.last().answer(true);
            return setup.finished.last().at(1).toUuid();
        }();
        QCOMPARE(setup.stateOf(unlocked), State::Unlocked);

        const qsizetype sent = setup.backend.requests.size();
        QVERIFY(!setup.sessions.allLocked());
        setup.sessions.lockAll(Reason::Closing);
        QStringList folders;
        for (const auto &request : setup.backend.requests.sliced(sent)) {
            QCOMPARE(request.kind, Kind::Lock);
            folders.append(request.folder);
        }
        QStringList expected{setup.registry.folderOf(failed), setup.registry.folderOf(unlocking),
                             setup.registry.folderOf(unlocked)};
        folders.sort();
        expected.sort();
        QCOMPARE(folders, expected);

        for (const auto &request : setup.backend.requests.sliced(sent)) {
            QVERIFY(!setup.sessions.allLocked());
            request.answer(true);
        }
        QVERIFY(setup.sessions.allLocked());
        QCOMPARE(setup.sessions.session(locked)->lockReason(), Reason::Kid);
        QCOMPARE(setup.sessions.session(failed)->lockReason(), Reason::Idle);
        QCOMPARE(setup.sessions.session(unlocking)->lockReason(), Reason::Closing);
        QCOMPARE(setup.sessions.session(unlocked)->lockReason(), Reason::Closing);

        setup.sessions.lockAll(Reason::Kid);
        QCOMPARE(setup.backend.requests.size(), sent + 3);
    }

    // The backend can do that when nobody uses the profile, for example.
    void backendLocksByItself()
    {
        Setup setup;
        const QUuid id = setup.create(u"school"_s);
        setup.sessions.backendLocked(id, Reason::Idle);
        QCOMPARE(setup.stateOf(id), State::Locking);
        QCOMPARE(setup.sessions.session(id)->lockReason(), Reason::Idle);
        setup.backend.answer(true);
        QCOMPARE(setup.stateOf(id), State::Locked);
        setup.sessions.backendLocked(QUuid::createUuid(), Reason::Idle);

        // Finished after all.
        const QUuid late = setup.create(u"late"_s);
        setup.sessions.session(late)->lock(Reason::Kid);
        setup.backend.answer(false);
        QCOMPARE(setup.stateOf(late), State::Locking);
        setup.sessions.backendLocked(late, Reason::None);
        setup.backend.answer(true);
        QCOMPARE(setup.stateOf(late), State::Locked);
        QCOMPARE(setup.sessions.session(late)->lockReason(), Reason::Kid);

        // Also one that isn't in the list yet.
        QCOMPARE(setup.sessions.create(u"new"_s, {}, rightPassword()), CreateResult::Created);
        const QUuid fresh(QFileInfo(setup.backend.requests.last().folder).fileName());
        setup.sessions.backendLocked(fresh, Reason::Sleep);
        QCOMPARE(setup.backend.requests.last().kind, Kind::Lock);
    }

    void locksAndRemoves()
    {
        Setup setup;
        const QUuid id = setup.create(u"school"_s);
        const QPointer<ProfileSession> session = setup.sessions.session(id);
        QSignalSpy removed(&setup.sessions, &ProfileSessions::removeFinished);
        QCOMPARE(setup.sessions.remove(id, u"home"_s), RemoveResult::UnknownProfile);
        QCOMPARE(setup.stateOf(id), State::Unlocked);

        QCOMPARE(setup.sessions.remove(id, u"school"_s), RemoveResult::Removed);
        // Asked for in another window, too: that is the same one.
        QCOMPARE(setup.sessions.remove(id, u"school"_s), RemoveResult::Removed);
        QCOMPARE(setup.stateOf(id), State::Locking);
        QCOMPARE(setup.backend.requests.last().kind, Kind::Lock);
        QCOMPARE(setup.folders().size(), 1);
        QVERIFY(!setup.registry.profile(id)->halfDeleted);
        setup.backend.answer(true);

        QCOMPARE(setup.backend.requests.last().kind, Kind::Remove);
        QCOMPARE(setup.backend.requests.last().folder, setup.registry.folderOf(id));
        QVERIFY(setup.registry.profile(id)->halfDeleted);
        QVERIFY(setup.sessions.isRemoving(id));
        QVERIFY(removed.isEmpty());
        setup.backend.answer(true);
        QCOMPARE(removed.size(), 1);
        QCOMPARE(removed.first().at(0).value<RemoveResult>(), RemoveResult::Removed);
        QCOMPARE(removed.first().at(1).toUuid(), id);
        QVERIFY(!setup.sessions.isRemoving(id));
        QVERIFY(!setup.sessions.session(id));
        QVERIFY(setup.folders().isEmpty());
        QTRY_VERIFY(!session);
        QCOMPARE(setup.backend.waiting(), 0);
        QCOMPARE(setup.sessions.remove(id, u"school"_s), RemoveResult::UnknownProfile);
    }

    void removesALockedOneWithoutItsPassword()
    {
        Setup setup;
        const QUuid id = setup.create(u"school"_s);
        setup.sessions.lockAll(Reason::Kid);
        setup.backend.answer(true);
        QCOMPARE(setup.sessions.remove(id, u"school"_s), RemoveResult::Removed);
        QCOMPARE(setup.backend.kinds(), QList<Kind>({Kind::Create, Kind::Lock, Kind::Remove}));
        setup.backend.answer(true);
        QVERIFY(setup.registry.profiles().isEmpty());
    }

    // While it is being unlocked in another window, or locked already.
    void removesWhateverStateItIsIn()
    {
        Setup setup;
        const QUuid id = setup.create(u"school"_s);
        setup.sessions.lockAll(Reason::Sleep);
        QCOMPARE(setup.sessions.remove(id, u"school"_s), RemoveResult::Removed);
        while (setup.backend.waiting())
            setup.backend.answer(true);
        QVERIFY(setup.registry.profiles().isEmpty());

        const QUuid next = setup.create(u"home"_s);
        setup.sessions.lockAll(Reason::Kid);
        setup.backend.answer(true);
        QVERIFY(setup.sessions.session(next)->unlock(rightPassword()));
        QCOMPARE(setup.sessions.remove(next, u"home"_s), RemoveResult::Removed);
        while (setup.backend.waiting())
            setup.backend.answer(true);
        QVERIFY(setup.registry.profiles().isEmpty());
        QVERIFY(setup.folders().isEmpty());
    }

    void nothingIsDeletedUnlessItIsLocked()
    {
        Setup setup;
        const QUuid id = setup.create(u"school"_s);
        QSignalSpy removed(&setup.sessions, &ProfileSessions::removeFinished);
        QCOMPARE(setup.sessions.remove(id, u"school"_s), RemoveResult::Removed);
        setup.backend.answer(false);
        QCOMPARE(removed.size(), 1);
        QCOMPARE(removed.first().at(0).value<RemoveResult>(), RemoveResult::NotLocked);
        QVERIFY(!setup.registry.profile(id)->halfDeleted);
        // Nobody waits for that any more.
        setup.sessions.backendLocked(id, Reason::None);
        setup.backend.answer(true);
        QCOMPARE(setup.stateOf(id), State::Locked);
        QCOMPARE(setup.folders().size(), 1);
        QCOMPARE(setup.backend.waiting(), 0);

        QCOMPARE(setup.sessions.remove(id, u"school"_s), RemoveResult::Removed);
        setup.backend.answer(true);
        QVERIFY(setup.registry.profiles().isEmpty());
    }

    void nothingIsDeletedWhileItsPasswordChanges()
    {
        Setup setup;
        const QUuid id = setup.create(u"school"_s);
        const QUuid other = setup.create(u"home"_s);
        QSignalSpy changing(&setup.sessions, &ProfileSessions::changingPasswordChanged);
        QVERIFY(setup.sessions.changePassword(id, rightPassword(), rightPassword(), {}));
        QCOMPARE(changing.size(), 1);
        QCOMPARE(changing.first().first().toUuid(), id);
        QVERIFY(setup.sessions.isChangingPassword(id));
        QVERIFY(!setup.sessions.isChangingPassword(other));
        QCOMPARE(setup.sessions.remove(id, u"school"_s), RemoveResult::Busy);
        QVERIFY(!setup.sessions.isRemoving(id));
        QCOMPARE(setup.stateOf(id), State::Unlocked);
        setup.backend.answer(PasswordChange::Done);
        QVERIFY(!setup.sessions.isChangingPassword(id));
        QCOMPARE(setup.sessions.remove(id, u"school"_s), RemoveResult::Removed);
    }

    void keepsWhatTheLockPageSaysAboutThePassword_data()
    {
        QTest::addColumn<PasswordChange>("result");
        QTest::newRow("done") << PasswordChange::Done;
        QTest::newRow("wrong password") << PasswordChange::WrongPassword;
        QTest::newRow("failed") << PasswordChange::Failed;
        QTest::newRow("unknown") << PasswordChange::Unknown;
    }

    void keepsWhatTheLockPageSaysAboutThePassword()
    {
        QFETCH(PasswordChange, result);
        Setup setup;
        const QUuid id = setup.create(u"school"_s);
        const auto change = [&] {
            return setup.sessions.changePassword(id, rightPassword(), rightPassword(), {});
        };
        // Who is told while it is open needs to hear it again only if it is still open what counts.
        QVERIFY(change());
        setup.backend.answer(result);
        const bool isUnknown = result == PasswordChange::Unknown;
        QCOMPARE(setup.sessions.passwordChange(id).has_value(), isUnknown);

        QVERIFY(change());
        setup.sessions.lockAll(Reason::Sleep);
        setup.backend.answer(result);
        QCOMPARE(setup.sessions.passwordChange(id), std::optional(result));
        setup.backend.answer(true);
        QCOMPARE(setup.stateOf(id), State::Locked);
        QCOMPARE(setup.sessions.passwordChange(id), std::optional(result));
        // A wrong password says nothing about it.
        QVERIFY(setup.sessions.session(id)->unlock(rightPassword()));
        setup.backend.answer(false);
        QCOMPARE(setup.sessions.passwordChange(id), std::optional(result));
        QVERIFY(setup.sessions.session(id)->unlock(rightPassword()));
        setup.backend.answer(true);
        QVERIFY(!setup.sessions.passwordChange(id));
    }

    // It stays open all the time.
    void laterChangeEndsTheDoubt_data()
    {
        QTest::addColumn<PasswordChange>("later");
        QTest::addColumn<bool>("isInDoubt");
        QTest::newRow("done") << PasswordChange::Done << false;
        QTest::newRow("failed") << PasswordChange::Failed << false;
        QTest::newRow("wrong password") << PasswordChange::WrongPassword << true;
    }

    void laterChangeEndsTheDoubt()
    {
        QFETCH(PasswordChange, later);
        QFETCH(bool, isInDoubt);
        Setup setup;
        const QUuid id = setup.create(u"school"_s);
        for (const PasswordChange result : {PasswordChange::Unknown, later}) {
            QVERIFY(setup.sessions.changePassword(id, rightPassword(), rightPassword(), {}));
            setup.backend.answer(result);
        }
        QCOMPARE(setup.sessions.passwordChange(id),
                 isInDoubt ? std::optional(PasswordChange::Unknown) : std::nullopt);
    }

    void passwordOnlyChangesWhereItCan()
    {
        Setup setup;
        const QUuid id = setup.create(u"school"_s);
        QVERIFY(!setup.sessions.changePassword(QUuid::createUuid(), rightPassword(),
                                               rightPassword(), {}));
        QCOMPARE(setup.sessions.remove(id, u"school"_s), RemoveResult::Removed);
        QVERIFY(!setup.sessions.changePassword(id, rightPassword(), rightPassword(), {}));
        while (setup.backend.waiting())
            setup.backend.answer(true);
        QCOMPARE(setup.backend.kinds(), QList<Kind>({Kind::Create, Kind::Lock, Kind::Remove}));
    }

    void renamedWhileItLocks()
    {
        Setup setup;
        const QUuid id = setup.create(u"school"_s);
        QSignalSpy removed(&setup.sessions, &ProfileSessions::removeFinished);
        QCOMPARE(setup.sessions.remove(id, u"school"_s), RemoveResult::Removed);
        QCOMPARE(setup.registry.setHandle(id, u"home"_s), RegistryResult::Done);
        setup.backend.answer(true);
        QCOMPARE(removed.size(), 1);
        QCOMPARE(removed.first().at(0).value<RemoveResult>(), RemoveResult::UnknownProfile);
        QVERIFY(!setup.registry.profile(id)->halfDeleted);
        QCOMPARE(setup.folders().size(), 1);
    }

    // Also after another start.
    void goesOnWithWhatIsLeft()
    {
        Setup setup;
        const QUuid id = setup.create(u"school"_s);
        setup.create(u"home"_s);
        setup.sessions.lockAll(Reason::Kid);
        while (setup.backend.waiting())
            setup.backend.answer(true);
        QSignalSpy removed(&setup.sessions, &ProfileSessions::removeFinished);
        QCOMPARE(setup.sessions.remove(id, u"school"_s), RemoveResult::Removed);
        setup.backend.answer(false);
        QCOMPARE(removed.last().at(0).value<RemoveResult>(), RemoveResult::FilesLeft);
        QVERIFY(setup.registry.profile(id)->halfDeleted);
        QVERIFY(setup.sessions.session(id));

        FakeProfileBackend backend;
        ProfileRegistry registry(setup.directory.path());
        ProfileSessions next(registry, backend);
        QVERIFY(backend.requests.isEmpty());
        next.goOnRemoving();
        QCOMPARE(backend.kinds(), QList<Kind>{Kind::Remove});
        QCOMPARE(backend.requests.first().folder, registry.folderOf(id));
        backend.answer(true);
        QCOMPARE(registry.profiles().size(), 1);
        QCOMPARE(registry.profiles().first().handle, u"home"_s);
        QCOMPARE(setup.folders().size(), 1);
    }

    // For example by another Wakaba.
    void profileRemovedByOthersIsStillLocked()
    {
        Setup setup;
        const QUuid id = setup.create(u"school"_s);
        const QUuid home = setup.create(u"home"_s);
        const QPointer<ProfileSession> session = setup.sessions.session(id);
        QCOMPARE(removedByOthers(setup, id), RegistryResult::Done);
        QCOMPARE(setup.registry.setHandle(home, u"new"_s), RegistryResult::Done);
        QVERIFY(!setup.sessions.session(id));

        setup.sessions.session(home)->lock(Reason::Kid);
        setup.backend.answer(true);
        QVERIFY(!setup.sessions.allLocked());
        setup.sessions.lockAll(Reason::Closing);
        QCOMPARE(setup.backend.requests.last().folder, setup.registry.folderOf(id));
        setup.backend.answer(true);
        QVERIFY(setup.sessions.allLocked());
        QTRY_VERIFY(!session);
    }

    void passwordAndOriginalPictureAreNowhere()
    {
        messages.clear();
        const QtMessageHandler before = qInstallMessageHandler(keepMessage);
        Setup setup;
        QTemporaryDir elsewhere;
        const QString original = elsewhere.filePath(u"GrandmaGarden2026.jpg"_s);
        const QByteArray jpeg = encoded(quarters({640, 480}), "JPG");
        QVERIFY(writeFile(original, withExif(jpeg, 6, "GrandmaGarden camera")));

        // Everything that writes, succeeding and failing.
        const auto picture = ProfilePicture::fromFile(original);
        QVERIFY(picture);
        QCOMPARE(setup.sessions.create(u"school"_s, picture, rightPassword()),
                 CreateResult::Created);
        setup.backend.answer(true);
        const QUuid id = setup.finished.last().at(1).toUuid();
        setup.sessions.lockAll(Reason::Kid);
        setup.backend.answer(false);
        setup.sessions.lockAll(Reason::Kid);
        setup.backend.answer(true);
        setup.sessions.session(id)->unlock(rightPassword());
        setup.backend.answer(false);
        setup.sessions.session(id)->unlock(rightPassword());
        setup.backend.answer(true);
        QCOMPARE(setup.stateOf(id), State::Unlocked);
        QCOMPARE(setup.registry.setHandle(id, u"home"_s), RegistryResult::Done);
        QCOMPARE(setup.registry.setPicture(id, picture), RegistryResult::Done);
        QCOMPARE(setup.sessions.create(u"HOME"_s, picture, rightPassword()),
                 CreateResult::HandleTaken);
        QCOMPARE(setup.sessions.create(u"other"_s, picture, rightPassword()),
                 CreateResult::Created);
        setup.backend.answer(false);
        qInstallMessageHandler(before);

        const auto forms = [](const QString &text) {
            const auto *units = reinterpret_cast<const char *>(text.utf16());
            return QByteArrayList{text.toUtf8(), QByteArray(units, text.size() * 2),
                                  text.toUtf8().toBase64().first(8), text.toUtf8().toHex()};
        };
        const QByteArrayList secrets =
                forms(FakeProfileBackend::rightPassword()) + forms(u"GrandmaGarden"_s);
        int files = 0;
        QDirIterator it(setup.directory.path(), QDir::Files | QDir::Hidden | QDir::System,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            ++files;
            const QByteArray content = path.toUtf8() + readFile(path);
            for (const QByteArray &secret : secrets)
                QVERIFY2(!content.contains(secret), qPrintable(path));
        }
        // The list and one picture.
        QCOMPARE(files, 2);
        for (const QString &message : std::as_const(messages)) {
            for (const QByteArray &secret : secrets)
                QVERIFY2(!message.toUtf8().contains(secret), qPrintable(message));
        }

        // Nor in anything the interface can read.
        const QMetaObject *meta = setup.sessions.session(id)->metaObject();
        for (int i = 0; i < meta->propertyCount(); ++i) {
            const QString value = meta->property(i).read(setup.sessions.session(id)).toString();
            QVERIFY(!value.contains(FakeProfileBackend::rightPassword()));
        }
    }
};

QTEST_GUILESS_MAIN(TestProfileSessions)
#include "tst_profilesessions.moc"
