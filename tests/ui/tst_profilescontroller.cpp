// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "idtext.h"
#include "fakeprofiles.h"
#include "passwordinput.h"
#include "profileicons.h"

#include <QInputMethodEvent>
#include <QSignalSpy>
#include <QTest>

#include <algorithm>
#include <functional>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

// Only the password field can hand over a password.
void type(const QString &text, const std::function<void(PasswordHandover *)> &take)
{
    PasswordInput input;
    QObject::connect(&input, &PasswordInput::submitted, take);
    QInputMethodEvent typed;
    typed.setCommitString(text);
    QCoreApplication::sendEvent(&input, &typed);
    input.submit();
}

} // namespace

class TestProfilesController : public QObject
{
    Q_OBJECT

private slots:
    void lockAvailabilityIncludesUnselectedSessions()
    {
        FakeProfiles fake;
        auto *controller = fake.controller();
        QVERIFY(!controller->canLockAll());
        fake.add(u"school"_s, u"meow"_s);
        fake.add(u"personal"_s, u"meow"_s);
        QVERIFY(!controller->canLockAll());
        const QUuid selected = controller->selected();
        const auto profiles = fake.sessions().registry().profiles();
        const auto other =
                std::find_if(profiles.begin(), profiles.end(),
                             [&](const Profile &profile) { return profile.id != selected; });
        QVERIFY(other != profiles.end());
        auto *session = fake.sessions().session(other->id);
        QSignalSpy changed(controller, &ProfilesController::lockAvailabilityChanged);
        QString password = u"meow"_s;
        session->unlock(Password::take(password));
        QVERIFY(controller->canLockAll());
        QVERIFY(!changed.isEmpty());
        QTRY_COMPARE(session->state(), ProfileSession::State::Unlocked);
        QVERIFY(controller->canLockAll());
        QVERIFY(controller->isLocked());
        QCOMPARE(controller->selected(), selected);
        changed.clear();
        session->lock(ProfileSession::LockReason::Kid);
        QVERIFY(controller->canLockAll());
        QTRY_VERIFY(!controller->canLockAll());
        QVERIFY(!changed.isEmpty());
        QCOMPARE(controller->selected(), selected);
    }

    void removingTheLastLockedProfileKeepsLockAllUnavailable()
    {
        FakeProfiles fake;
        fake.add(u"school"_s, u"meow"_s);
        auto *controller = fake.controller();
        QSignalSpy changed(controller, &ProfilesController::lockAvailabilityChanged);
        controller->remove(controller->profileId(), u"school"_s);
        QTRY_VERIFY(!controller->hasProfiles());
        QVERIFY(!controller->canLockAll());
        QVERIFY(!changed.isEmpty());
    }

    void renames()
    {
        FakeProfiles fake;
        fake.add(u"school"_s, u"meow"_s);
        fake.add(u"personal"_s, u"meow"_s);
        auto *controller = fake.controller();
        FakeSettingsStore store(fake.sessions());
        ProfilesController other(fake.sessions(), store);
        other.show(controller->selected());
        const QString id = controller->profileId();
        QVERIFY(!controller->rename(id, u"school"_s, u"science"_s));
        type(u"meow"_s, [&](PasswordHandover *password) { controller->unlock(password); });
        QTRY_VERIFY(!controller->isLocked());
        QCOMPARE(controller->newHandleProblem(u"Personal"_s), int(HandleProblem::Taken));
        QCOMPARE(controller->newHandleProblem(u"School"_s), int(HandleProblem::None));
        QCOMPARE(controller->handleProblem(u"School"_s), int(HandleProblem::Taken));

        QVERIFY(controller->rename(id, u"school"_s, u"science"_s));
        QVERIFY(controller->managementProblem().isEmpty());
        QVERIFY(!controller->isLocked());
        QCOMPARE(controller->handle(), u"science"_s);
        QCOMPARE(other.handle(), u"science"_s);
        QCOMPARE(other.profileId(), id);
        // The form of the other window still has the old one.
        QVERIFY(!other.rename(id, u"school"_s, u"history"_s));
        QVERIFY(!other.managementProblem().isEmpty());
        QVERIFY(controller->managementProblem().isEmpty());
        QVERIFY(!controller->rename(id, u"science"_s, u"personal"_s));
        QVERIFY(!controller->managementProblem().isEmpty());
        controller->forgetManagementProblem();
        QVERIFY(controller->managementProblem().isEmpty());
        QCOMPARE(controller->handle(), u"science"_s);
    }

    void removesOnlyWhatIsConfirmed()
    {
        FakeProfiles fake;
        fake.add(u"school"_s, u"meow"_s);
        fake.add(u"personal"_s, u"meow"_s);
        auto *controller = fake.controller();
        const QString id = controller->profileId();
        const QString other = idToText(controller->idOf(u"personal"_s));
        for (const auto &[wantedId, handle] :
             {std::pair(id, u"School"_s), std::pair(id, QString()), std::pair(other, u"personal"_s),
              std::pair(QString(), u"school"_s)}) {
            controller->forgetManagementProblem();
            controller->remove(wantedId, handle);
            QVERIFY(!controller->managementProblem().isEmpty());
            QVERIFY(!controller->isRemoving());
        }
        QCOMPARE(fake.sessions().registry().profiles().size(), 2);
        controller->remove(id, u"school"_s);
        QVERIFY(controller->isRemoving());
        QVERIFY(controller->managementProblem().isEmpty());
        QTRY_COMPARE(fake.sessions().registry().profiles().size(), 1);
        QVERIFY(controller->selected().isNull());
        QVERIFY(controller->managementProblem().isEmpty());
    }

    // It stays, and can only be deleted.
    void halfDeletedProfile()
    {
        FakeProfiles fake;
        fake.add(u"school"_s, u"meow"_s);
        auto *controller = fake.controller();
        const QString id = controller->profileId();
        fake.setFailsToRemove(true);
        // Nobody is told that something is left while it is still at work.
        QList<bool> told;
        connect(controller, &ProfilesController::managementChanged, controller, [&] {
            if (controller->isRemoving())
                told << controller->isHalfDeleted();
        });
        controller->remove(id, u"school"_s);
        QTRY_VERIFY(!controller->isRemoving());
        QVERIFY(controller->isHalfDeleted());
        QVERIFY(!told.isEmpty() && !told.contains(true));
        type(u"meow"_s, [&](PasswordHandover *password) { controller->unlock(password); });
        QCOMPARE(controller->unlockAttempt(), int(ProfilesController::UnlockIdle));
        QVERIFY(controller->isLocked());
        fake.setFailsToRemove(false);
        controller->remove({}, {});
        QVERIFY(!controller->isRemoving());
        controller->remove(id, {});
        QVERIFY(controller->isHalfDeleted());
        QTRY_VERIFY(!controller->hasProfiles());
    }

    void profileThatCannotBeLockedIsNotDeleted()
    {
        FakeProfiles fake;
        fake.add(u"school"_s, u"meow"_s);
        auto *controller = fake.controller();
        type(u"meow"_s, [&](PasswordHandover *password) { controller->unlock(password); });
        QTRY_VERIFY(!controller->isLocked());
        fake.setFailsToLock(true);
        controller->remove(controller->profileId(), u"school"_s);
        QTRY_VERIFY(!controller->managementProblem().isEmpty());
        QVERIFY(!controller->isRemoving());
        QVERIFY(!controller->isHalfDeleted());
        fake.setFailsToLock(false);
        controller->remove(controller->profileId(), u"school"_s);
        QTRY_VERIFY(!controller->hasProfiles());
    }

    // Two windows, each with a controller of its own.
    void windowsSelectAndTryApart()
    {
        FakeProfiles fake;
        fake.add(u"school"_s, u"meow"_s);
        fake.add(u"personal"_s, u"meow"_s);
        FakeSettingsStore store(fake.sessions());
        ProfilesController first(fake.sessions(), store);
        ProfilesController second(fake.sessions(), store);
        QVERIFY(first.selected().isNull());
        QVERIFY(first.isLocked());
        first.show(first.idOf(u"school"_s));
        QVERIFY(second.selected().isNull());
        second.show(first.selected());
        QCOMPARE(second.handle(), u"school"_s);
        const QUuid personal = first.idOf(u"personal"_s);
        QVERIFY(first.isHandleOf(u"personal"_s, idToText(personal)));
        QVERIFY(!first.isHandleOf(u"school"_s, idToText(personal)));
        QVERIFY(!first.isHandleOf(u"personal"_s, {}));
        QVERIFY(!first.isHandleOf(u"nobody"_s, {}));

        const auto unlock = [](ProfilesController &controller, const QString &text) {
            type(text, [&](PasswordHandover *password) { controller.unlock(password); });
        };
        QSignalSpy started(&first, &ProfilesController::unlockStarted);
        QSignalSpy startedElsewhere(&second, &ProfilesController::unlockStarted);
        unlock(first, u"wuff"_s);
        QCOMPARE(started.size(), 1);
        QCOMPARE(started.first().first().toUuid(), first.selected());
        QCOMPARE(startedElsewhere.size(), 0);
        QTRY_COMPARE(first.unlockAttempt(), int(ProfilesController::UnlockRefused));
        // Only who has tried hears it, also when the other one tries later.
        QCOMPARE(second.unlockAttempt(), int(ProfilesController::UnlockIdle));
        unlock(second, u"wuff"_s);
        QTRY_COMPARE(second.unlockAttempt(), int(ProfilesController::UnlockRefused));
        unlock(first, u"meow"_s);
        QTRY_VERIFY(!first.isLocked());
        QVERIFY(!second.isLocked());

        // This is about the profile, so both say it, and so does a window that comes later.
        QVERIFY(fake.sessions().session(first.selected())->lock(ProfileSession::LockReason::Idle));
        QTRY_COMPARE(first.lockProgress(), int(ProfileSession::LockProgress::Done));
        fake.sessions().noteChangesLost(first.selected());
        ProfilesController third(fake.sessions(), store);
        third.show(first.selected());
        for (const ProfilesController *controller : {&first, &second, &third}) {
            QVERIFY(controller->changesLost());
            QCOMPARE(controller->idleMinutes(), 15);
        }
        unlock(second, u"meow"_s);
        QTRY_VERIFY(!second.isLocked());
        QVERIFY(!first.changesLost());
    }

    void defaultPicturesFollowTheRegistry()
    {
        FakeProfiles fake;
        fake.add(u"old"_s, u"meow"_s);
        ProfilesController &controller = *fake.controller();
        QVERIFY(controller.iconId().isEmpty());
        QSet<QString> used;
        QSignalSpy created(&controller, &ProfilesController::created);
        for (const auto &name : {u"school"_s, u"personal"_s, u"general"_s}) {
            const auto expected = controller.newIconId();
            QVERIFY(!expected.isEmpty() && !used.contains(expected));
            type(u"meow"_s, [&](PasswordHandover *password) { controller.create(name, password); });
            QTRY_COMPARE(created.size(), 1);
            controller.show(created.takeFirst().first().toUuid());
            QCOMPARE(controller.iconId(), expected);
            used.insert(expected);
        }
        controller.show(controller.idOf(u"old"_s));
        QVERIFY(controller.iconId().isEmpty());
        fake.sessions().lockAll(ProfileSession::LockReason::Closing);
        QTRY_VERIFY(fake.sessions().allLocked());
    }

    void colorOfAProfile()
    {
        FakeProfiles fake;
        ProfilesController &controller = *fake.controller();
        QSignalSpy created(&controller, &ProfilesController::created);
        controller.chooseColor(u"rose"_s);
        QCOMPARE(controller.newColorId(), u"rose"_s);
        controller.forgetNewProfile();
        QVERIFY(controller.newColorId().isEmpty());
        controller.chooseColor(u"mint"_s);
        type(u"meow"_s,
             [&](PasswordHandover *password) { controller.create(u"school"_s, password); });
        // Too late for that one.
        controller.chooseColor(u"rose"_s);
        QTRY_COMPARE(created.size(), 1);
        QVERIFY(controller.newColorId().isEmpty());
        QVERIFY(controller.colorId().isEmpty());
        controller.show(created.first().first().toUuid());
        QCOMPARE(controller.colorId(), u"mint"_s);

        // A second window hears of it at once.
        FakeSettingsStore store(fake.sessions());
        ProfilesController second(fake.sessions(), store);
        second.show(controller.selected());
        QSignalSpy changed(&second, &ProfilesController::selectedChanged);
        QVERIFY(controller.setColor(u"violet"_s));
        QCOMPARE(second.colorId(), u"violet"_s);
        QVERIFY(!changed.isEmpty());
        // While it is locked the bar still has its color, and nobody changes it.
        fake.sessions().lockAll(ProfileSession::LockReason::Closing);
        QTRY_VERIFY(controller.isLocked());
        QCOMPARE(controller.colorId(), u"violet"_s);
        QVERIFY(!controller.setColor(u"rose"_s));
        QCOMPARE(controller.colorId(), u"violet"_s);
    }

    void newIconIsNoneThatIsShownElsewhere()
    {
        FakeProfiles fake;
        ProfilesController &controller = *fake.controller();
        QSignalSpy changed(&controller, &ProfilesController::newProfileChanged);
        const QString first = controller.newIconId();
        controller.setOtherIcons({first});
        QCOMPARE(changed.size(), 1);
        const QString second = controller.newIconId();
        QVERIFY(!second.isEmpty() && second != first);
        controller.setOtherIcons({first, second});
        QVERIFY(!QSet<QString>({first, second}).contains(controller.newIconId()));
        // What the kid has picked stays.
        controller.chooseIcon(first);
        QCOMPARE(controller.newIconId(), first);
        controller.forgetNewProfile();

        // When there is no free one, only the other profiles count.
        QSet<QString> all;
        const ProfileIcons icons;
        for (QString next = icons.nextIcon(all); !all.contains(next); next = icons.nextIcon(all))
            all.insert(next);
        QCOMPARE(all.size(), icons.rowCount({}));
        controller.setOtherIcons(all);
        QCOMPARE(controller.newIconId(), first);
    }

    void newProfileOpensWhereItWasMade()
    {
        FakeProfiles fake;
        FakeSettingsStore store(fake.sessions());
        ProfilesController first(fake.sessions(), store);
        ProfilesController second(fake.sessions(), store);
        QSignalSpy created(&first, &ProfilesController::created);
        QSignalSpy started(&first, &ProfilesController::createStarted);
        QSignalSpy createdElsewhere(&second, &ProfilesController::created);
        type(u"meow"_s, [&](PasswordHandover *password) { first.create(u"school"_s, password); });
        QTRY_COMPARE(created.size(), 1);
        QCOMPARE(started.size(), 1);
        // Whoever has the window decides whether it is shown now.
        QCOMPARE(created.first().first().toUuid(), first.idOf(u"school"_s));
        QVERIFY(first.selected().isNull());
        QVERIFY(second.hasProfiles());
        QVERIFY(second.selected().isNull());
        QCOMPARE(createdElsewhere.size(), 0);
        QCOMPARE(second.createAttempt(), int(ProfilesController::CreateIdle));
        fake.sessions().lockAll(ProfileSession::LockReason::Closing);
        QTRY_VERIFY(fake.sessions().allLocked());
    }
};

QTEST_MAIN(TestProfilesController)
#include "tst_profilescontroller.moc"
