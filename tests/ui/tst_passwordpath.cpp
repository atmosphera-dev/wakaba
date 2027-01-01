// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fakeprofiles.h"
#include "idtext.h"
#include "passwordinput.h"

#include <QCoreApplication>
#include <QInputMethodEvent>
#include <QMetaMethod>
#include <QMetaProperty>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QSignalSpy>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

// Passwords typed into the real input, for the real profiles, with a backend that says
// what it got.
class TestPasswordPath : public QObject
{
    Q_OBJECT

private:
    // Types a password as one keyboard or another does, and gives it to a receiver.
    template <typename Receiver>
    static void submit(const QString &text, Receiver receiver)
    {
        PasswordInput input;
        QInputMethodEvent event;
        event.setCommitString(text);
        QCoreApplication::sendEvent(&input, &event);
        PasswordHandover *seen = nullptr;
        connect(&input, &PasswordInput::submitted, &input, [&](PasswordHandover *password) {
            seen = password;
            receiver(password);
            // The controller took it, so nobody else can.
            QVERIFY(password->take().isEmpty());
        });
        input.submit();
        QVERIFY(seen);
        QVERIFY(input.isEmpty());
    }

    // As a window does it when its kid has waited for the new profile.
    static void showNew(ProfilesController &controller)
    {
        connect(&controller, &ProfilesController::created, &controller, &ProfilesController::show);
    }

private slots:
    void creatingIsPublishedBeforeDeferredBackendWork()
    {
        FakeProfiles fake;
        ProfilesController &controller = *fake.controller();
        showNew(controller);
        std::function<void()> work;
        controller.setCreateDispatch([&](std::function<void()> next) {
            QCOMPARE(controller.createAttempt(), int(ProfilesController::CreateWorking));
            QVERIFY(fake.receivedPasswords().isEmpty());
            work = std::move(next);
        });
        submit(u"caf\u00e9"_s,
               [&](PasswordHandover *password) { controller.create(u"school"_s, password); });
        QVERIFY(work);
        QVERIFY(fake.receivedPasswords().isEmpty());
        work();
        QCOMPARE(fake.receivedPasswords(), QStringList{u"caf\u00e9"_s});
        QTRY_VERIFY(controller.hasProfiles());
        QVERIFY(!controller.isLocked());
    }

    void cancelledDispatchCannotCreateLater()
    {
        FakeProfiles fake;
        ProfilesController &controller = *fake.controller();
        std::function<void()> work;
        controller.setCreateDispatch([&](std::function<void()> next) { work = std::move(next); });
        submit(u"not retained"_s,
               [&](PasswordHandover *password) { controller.create(u"school"_s, password); });
        controller.cancelPendingCreate();
        QCOMPARE(controller.createAttempt(), int(ProfilesController::CreateIdle));
        work();
        QVERIFY(fake.receivedPasswords().isEmpty());
        QVERIFY(!controller.hasProfiles());
    }

    void dispatchCannotOutliveItsController()
    {
        std::function<void()> work;
        {
            FakeProfiles fake;
            ProfilesController &controller = *fake.controller();
            controller.setCreateDispatch(
                    [&](std::function<void()> next) { work = std::move(next); });
            submit(u"not retained"_s,
                   [&](PasswordHandover *password) { controller.create(u"school"_s, password); });
        }
        // QPointer prevents a stale controller call and releases the secret.
        work();
        work = {};
    }

    void cancelledGenerationCannotReplaceNewSubmission()
    {
        FakeProfiles fake;
        ProfilesController &controller = *fake.controller();
        showNew(controller);
        QList<std::function<void()>> work;
        controller.setCreateDispatch(
                [&](std::function<void()> next) { work.append(std::move(next)); });
        submit(u"old"_s,
               [&](PasswordHandover *password) { controller.create(u"old"_s, password); });
        controller.cancelPendingCreate();
        submit(u"new"_s,
               [&](PasswordHandover *password) { controller.create(u"new"_s, password); });
        work.first()();
        QVERIFY(fake.receivedPasswords().isEmpty());
        work.last()();
        QTRY_VERIFY(controller.hasProfiles());
        QCOMPARE(controller.handle(), u"new"_s);
        QCOMPARE(fake.receivedPasswords(), QStringList{u"new"_s});
    }

    void spellings_data()
    {
        QTest::addColumn<QString>("chosen");
        QTest::addColumn<QString>("typed");
        QTest::addColumn<bool>("opens");
        QTest::newRow("same") << u"caf\u00e9"_s << u"caf\u00e9"_s << true;
        QTest::newRow("chosen in one letter") << u"caf\u00e9"_s << u"cafe\u0301"_s << true;
        QTest::newRow("chosen in two") << u"cafe\u0301"_s << u"caf\u00e9"_s << true;
        QTest::newRow("without the accent") << u"caf\u00e9"_s << u"cafe"_s << false;
    }

    void spellings()
    {
        QFETCH(const QString, chosen);
        QFETCH(const QString, typed);
        QFETCH(const bool, opens);
        FakeProfiles fake;
        ProfilesController &controller = *fake.controller();
        showNew(controller);
        QSignalSpy created(&controller, &ProfilesController::created);

        submit(chosen,
               [&](PasswordHandover *password) { controller.create(u"school"_s, password); });
        QVERIFY(created.wait());
        QVERIFY(!controller.isLocked());
        controller.lock();
        QTRY_COMPARE(controller.lockProgress(), 0);
        QVERIFY(controller.isLocked());

        submit(typed, [&](PasswordHandover *password) { controller.unlock(password); });
        QCOMPARE(controller.unlockAttempt(), int(ProfilesController::UnlockChecking));
        QTRY_VERIFY(controller.unlockAttempt() != ProfilesController::UnlockChecking);
        QCOMPARE(controller.isLocked(), !opens);
        // Each came once, in one spelling.
        const QStringList got = fake.receivedPasswords();
        QCOMPARE(got.size(), 2);
        QCOMPARE(got.first(), u"caf\u00e9"_s);
        QCOMPARE(got.last() == got.first(), opens);
    }

    // Two inputs, and what they hold goes to the controller in one call.
    static void change(ProfilesController &controller, const QString &id, const QString &current,
                       const QString &next)
    {
        submit(current, [&](PasswordHandover *from) {
            submit(next, [&](PasswordHandover *to) { controller.changePassword(id, from, to); });
        });
    }

    void changing()
    {
        FakeProfiles fake;
        fake.add(u"school"_s, u"caf\u00e9"_s);
        ProfilesController &controller = *fake.controller();
        const QString id = controller.profileId();
        QVERIFY(controller.canChangePassword());
        // While it is locked, nothing gets there.
        change(controller, id, u"caf\u00e9"_s, u"new"_s);
        QCOMPARE(controller.passwordResult(), int(ProfilesController::PasswordFailed));
        QVERIFY(fake.receivedPasswords().isEmpty());
        submit(u"caf\u00e9"_s, [&](PasswordHandover *password) { controller.unlock(password); });
        QTRY_VERIFY(!controller.isLocked());

        change(controller, id, u"cafe"_s, u"ne\u0301w"_s);
        QVERIFY(controller.isChangingPassword());
        QCOMPARE(controller.passwordResult(), int(ProfilesController::PasswordNone));
        // Nothing else can be done to it meanwhile.
        QVERIFY(!controller.rename(id, u"school"_s, u"den"_s));
        QVERIFY(!controller.managementProblem().isEmpty());
        controller.forgetManagementProblem();
        controller.remove(id, u"school"_s);
        QVERIFY(!controller.isRemoving());
        QVERIFY(!controller.managementProblem().isEmpty());
        const qsizetype received = fake.receivedPasswords().size();
        change(controller, id, u"caf\u00e9"_s, u"other"_s);
        QCOMPARE(fake.receivedPasswords().size(), received);
        QTRY_COMPARE(controller.passwordResult(), int(ProfilesController::PasswordWrong));
        QVERIFY(!controller.isChangingPassword());
        QVERIFY(!controller.isLocked());

        // In one spelling, whatever keyboard it is.
        change(controller, id, u"cafe\u0301"_s, u"ne\u0301w"_s);
        QTRY_COMPARE(controller.passwordResult(), int(ProfilesController::PasswordDone));
        QCOMPARE(fake.receivedPasswords().last(), u"n\u00e9w"_s);
        controller.forgetPasswordResult();
        QCOMPARE(controller.passwordResult(), int(ProfilesController::PasswordNone));
        controller.lock();
        QTRY_COMPARE(controller.lockProgress(), 0);
        submit(u"caf\u00e9"_s, [&](PasswordHandover *password) { controller.unlock(password); });
        QTRY_COMPARE(controller.unlockAttempt(), int(ProfilesController::UnlockRefused));
        submit(u"n\u00e9w"_s, [&](PasswordHandover *password) { controller.unlock(password); });
        QTRY_VERIFY(!controller.isLocked());
    }

    void changeEndsInWords_data()
    {
        QTest::addColumn<PasswordChange>("change");
        QTest::addColumn<int>("result");
        QTest::newRow("failed") << PasswordChange::Failed
                                << int(ProfilesController::PasswordFailed);
        QTest::newRow("unknown") << PasswordChange::Unknown
                                 << int(ProfilesController::PasswordUnknown);
    }

    // Two windows: both see that it is under way, and the one that asked hears the end. It is
    // kept until the kid is back at that profile.
    void changeEndsInWords()
    {
        QFETCH(PasswordChange, change);
        QFETCH(int, result);
        FakeProfiles fake;
        fake.add(u"school"_s, u"meow"_s);
        fake.add(u"home"_s, u"meow"_s);
        ProfilesController &controller = *fake.controller();
        FakeSettingsStore store(fake.sessions());
        ProfilesController other(fake.sessions(), store);
        const QUuid school = controller.selected();
        other.show(school);
        submit(u"meow"_s, [&](PasswordHandover *password) { controller.unlock(password); });
        QTRY_VERIFY(!controller.isLocked());
        fake.backend().changeEndsWith = change;
        TestPasswordPath::change(controller, controller.profileId(), u"meow"_s, u"new"_s);
        QVERIFY(other.isChangingPassword());
        // Of another profile, so nothing is done.
        TestPasswordPath::change(controller, idToText(controller.idOf(u"home"_s)), u"meow"_s,
                                 u"new"_s);
        controller.show(controller.idOf(u"home"_s));
        QVERIFY(!controller.isChangingPassword());
        QTRY_VERIFY(!other.isChangingPassword());
        QCOMPARE(controller.passwordResult(), int(ProfilesController::PasswordNone));
        QCOMPARE(other.passwordResult(), int(ProfilesController::PasswordNone));
        controller.show(school);
        QCOMPARE(controller.passwordResult(), result);
        controller.show({});
        controller.show(school);
        QCOMPARE(controller.passwordResult(), int(ProfilesController::PasswordNone));
    }

    // Every window that shows its lock page says what counts, until it is unlocked again.
    void lockedWhileItChanges()
    {
        constexpr int none = ProfilesController::PasswordNone;
        constexpr int done = ProfilesController::PasswordDone;
        FakeProfiles fake;
        fake.add(u"school"_s, u"meow"_s);
        fake.add(u"home"_s, u"meow"_s);
        ProfilesController &controller = *fake.controller();
        FakeSettingsStore store(fake.sessions());
        ProfilesController other(fake.sessions(), store);
        other.show(controller.selected());
        submit(u"meow"_s, [&](PasswordHandover *password) { controller.unlock(password); });
        QTRY_VERIFY(!controller.isLocked());
        change(controller, controller.profileId(), u"meow"_s, u"new"_s);
        fake.lockAll();
        QVERIFY(controller.isLocked());
        QCOMPARE(controller.lockedPasswordResult(), none);
        QSignalSpy told(&other, &ProfilesController::passwordChangeChanged);
        QTRY_COMPARE(controller.lockedPasswordResult(), done);
        QCOMPARE(other.lockedPasswordResult(), done);
        QVERIFY(!told.isEmpty());
        QTRY_COMPARE(controller.lockProgress(), 0);
        // Also for who comes later, and not for another profile.
        ProfilesController late(fake.sessions(), store);
        late.show(controller.idOf(u"home"_s));
        QCOMPARE(late.lockedPasswordResult(), none);
        late.show(controller.selected());
        QCOMPARE(late.lockedPasswordResult(), done);

        submit(u"meow"_s, [&](PasswordHandover *password) { other.unlock(password); });
        QTRY_COMPARE(other.unlockAttempt(), int(ProfilesController::UnlockRefused));
        QCOMPARE(other.lockedPasswordResult(), done);
        submit(u"new"_s, [&](PasswordHandover *password) { other.unlock(password); });
        QTRY_VERIFY(!controller.isLocked());
        // The settings don't say it a second time, and neither does the next lock.
        QCOMPARE(controller.passwordResult(), none);
        fake.lockAll();
        for (const ProfilesController *window : {&controller, &other, &late})
            QCOMPARE(window->lockedPasswordResult(), none);
    }

    // Who has read it in the settings reads it again on the lock page: it is still open.
    void unknownUntilItIsUnlocked()
    {
        FakeProfiles fake;
        fake.add(u"school"_s, u"meow"_s);
        fake.backend().changeEndsWith = PasswordChange::Unknown;
        ProfilesController &controller = *fake.controller();
        submit(u"meow"_s, [&](PasswordHandover *password) { controller.unlock(password); });
        QTRY_VERIFY(!controller.isLocked());
        change(controller, controller.profileId(), u"meow"_s, u"new"_s);
        QTRY_COMPARE(controller.passwordResult(), int(ProfilesController::PasswordUnknown));
        QCOMPARE(controller.lockedPasswordResult(), int(ProfilesController::PasswordNone));
        controller.forgetPasswordResult();
        controller.lock();
        QCOMPARE(controller.lockedPasswordResult(), int(ProfilesController::PasswordUnknown));
    }

    void engineThatCannotChangePasswords()
    {
        FakeProfiles fake;
        fake.backend().canChange = false;
        fake.add(u"school"_s, u"meow"_s);
        ProfilesController &controller = *fake.controller();
        QVERIFY(!controller.canChangePassword());
        submit(u"meow"_s, [&](PasswordHandover *password) { controller.unlock(password); });
        QTRY_VERIFY(!controller.isLocked());
        const qsizetype received = fake.receivedPasswords().size();
        change(controller, controller.profileId(), u"meow"_s, u"new"_s);
        QCOMPARE(controller.passwordResult(), int(ProfilesController::PasswordFailed));
        QCOMPARE(fake.receivedPasswords().size(), received);
    }

    // Neither a property nor a signal nor a result gives it to QML.
    void isNotReadableFromTheController()
    {
        FakeProfiles fake;
        ProfilesController &controller = *fake.controller();
        submit(u"tr0ub4dor"_s,
               [&](PasswordHandover *password) { controller.create(u"school"_s, password); });
        const QMetaObject *meta = controller.metaObject();
        for (int i = 0; i < meta->propertyCount(); ++i)
            QVERIFY(!meta->property(i).read(&controller).toString().contains(u"tr0ub4dor"));
        for (int i = meta->methodOffset(); i < meta->methodCount(); ++i) {
            for (const QByteArray &type : meta->method(i).parameterTypes())
                QVERIFY(type != "wakaba::Password");
            QVERIFY(meta->method(i).returnMetaType() != QMetaType::fromType<QString>());
        }
    }
};

QTEST_MAIN(TestPasswordPath)
#include "tst_passwordpath.moc"
