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
        QCOMPARE(fake.sessions().remove(controller->selected()),
                 ProfileSessions::RemoveResult::Removed);
        QVERIFY(!controller->hasProfiles());
        QVERIFY(!controller->canLockAll());
        QVERIFY(!changed.isEmpty());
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
