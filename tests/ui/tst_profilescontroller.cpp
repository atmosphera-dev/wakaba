// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fakeprofiles.h"
#include "profilesettingseditor.h"

#include <QSignalSpy>
#include <QTest>

#include <algorithm>

using namespace wakaba;
using namespace Qt::StringLiterals;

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
