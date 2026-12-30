// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fakeprofiles.h"
#include "passwordinput.h"
#include "profilesettingseditor.h"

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
        using Start = ProfilesController::Start;
        ProfilesController first(fake.sessions(), store, nullptr, Start::NoProfile);
        ProfilesController second(fake.sessions(), store, nullptr, Start::NoProfile);
        QVERIFY(first.selected().isNull());
        QVERIFY(first.isLocked());
        first.select(u"school"_s);
        QVERIFY(second.selected().isNull());
        second.show(first.selected());
        QCOMPARE(second.handle(), u"school"_s);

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
        ProfilesController third(fake.sessions(), store, nullptr, Start::NoProfile);
        third.show(first.selected());
        for (const ProfilesController *controller : {&first, &second, &third}) {
            QVERIFY(controller->changesLost());
            QCOMPARE(controller->idleMinutes(), 15);
        }
        unlock(second, u"meow"_s);
        QTRY_VERIFY(!second.isLocked());
        QVERIFY(!first.changesLost());
    }

    void newProfileOpensWhereItWasMade()
    {
        FakeProfiles fake;
        FakeSettingsStore store(fake.sessions());
        using Start = ProfilesController::Start;
        ProfilesController first(fake.sessions(), store, nullptr, Start::NoProfile);
        ProfilesController second(fake.sessions(), store, nullptr, Start::NoProfile);
        QSignalSpy created(&first, &ProfilesController::created);
        QSignalSpy started(&first, &ProfilesController::createStarted);
        QSignalSpy createdElsewhere(&second, &ProfilesController::created);
        type(u"meow"_s, [&](PasswordHandover *password) { first.create(u"school"_s, password); });
        QTRY_COMPARE(created.size(), 1);
        QCOMPARE(started.size(), 1);
        QCOMPARE(first.handle(), u"school"_s);
        QVERIFY(second.hasProfiles());
        QVERIFY(second.selected().isNull());
        QCOMPARE(createdElsewhere.size(), 0);
        QCOMPARE(second.createAttempt(), int(ProfilesController::CreateIdle));
        fake.sessions().lockAll(ProfileSession::LockReason::Closing);
        QTRY_VERIFY(fake.sessions().allLocked());
    }

    void externalEditorRefreshesTheOriginalProfilesIdleReason()
    {
        FakeProfiles fake;
        fake.add(u"school"_s, u"meow"_s);
        fake.add(u"personal"_s, u"meow"_s);
        FakeSettingsStore store(fake.sessions());
        ProfilesController controller(fake.sessions(), store);
        const QUuid id = controller.selected();
        QString password = u"meow"_s;
        QVERIFY(fake.sessions().session(id)->unlock(Password::take(password)));
        QTRY_VERIFY(!controller.isLocked());
        ProfileSettingsEditor editor(store, id);
        QVERIFY(editor.available());
        controller.select(u"personal"_s);
        QVERIFY(controller.selected() != id);
        editor.setLockMinutes(1);
        controller.refreshSettings(id);
        QVERIFY(fake.sessions().session(id)->lock(ProfileSession::LockReason::Idle));
        QTRY_COMPARE(fake.sessions().session(id)->state(), ProfileSession::State::Locked);
        controller.select(u"school"_s);
        QCOMPARE(controller.idleMinutes(), 1);
        // A locked or missing setting cannot replace the last accepted value.
        controller.refreshSettings(id);
        controller.refreshSettings(QUuid::createUuid());
        QCOMPARE(controller.idleMinutes(), 1);
    }
};

QTEST_MAIN(TestProfilesController)
#include "tst_profilescontroller.moc"
