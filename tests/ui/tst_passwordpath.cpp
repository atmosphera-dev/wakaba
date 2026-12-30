// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fakeprofiles.h"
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
