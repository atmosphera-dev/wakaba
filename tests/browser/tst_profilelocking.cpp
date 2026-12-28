// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "alloyprofilebackend.h"
#include "encryptedprofile.h"
#include "engine.h"
#include "fakealloyprofile.h"
#include "idtext.h"
#include "profilewindows.h"
#include "windowfortests.h"

#include <QDir>
#include <QFileInfo>
#include <QQmlEngine>
#include <QTemporaryDir>

using namespace wakaba;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace {

class Setup
{
public:
    AlloyCalls calls()
    {
        AlloyCalls result;
        result.open = [this](const QString &folder) {
            return CefRefPtr<AlloyProfile>(native.value(QUuid(QFileInfo(folder).fileName())));
        };
        result.makeContext = [](CefRefPtr<AlloyProfile>, AlloyCalls::ContextReady ready) {
            ready(true, nullptr);
        };
        result.flushCookies = [this](CefRefPtr<CefRequestContext>, std::function<void()> done) {
            flushes.push_back(std::move(done));
            return true;
        };
        return result;
    }

    explicit Setup(ProfileTimes times = {})
        : engine(std::make_unique<AlloyProfileBackend>(calls(), times)),
          services(engine, qml, directory.path())
    {
        engine.profiles()->start();
    }

    ~Setup()
    {
        services.sessions()->lockAll(ProfileSession::LockReason::Sleep);
        for (const auto &profile : native)
            profile->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QCoreApplication::processEvents();
    }

    bool add(const QString &handle)
    {
        auto &registry = services.sessions()->registry();
        const auto id = registry.prepareNew();
        if (!id || !QDir().mkpath(registry.folderOf(*id)))
            return false;
        native[*id] = new FakeAlloyProfile;
        if (registry.add(*id, handle) != RegistryResult::Done)
            return false;
        QString text = u"test password"_s;
        if (!services.sessions()->session(*id)->unlock(Password::take(text)))
            return false;
        return QTest::qWaitFor([&] {
            return services.sessions()->session(*id)->state() == ProfileSession::State::Unlocked;
        });
    }

    QTemporaryDir directory;
    QHash<QUuid, CefRefPtr<FakeAlloyProfile>> native;
    std::vector<std::function<void()>> flushes;
    Engine engine;
    QQmlEngine qml;
    ProfileWindows services;
};

} // namespace

class TestProfileLocking : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        QTest::failOnWarning(QRegularExpression(u".*TypeError.*"_s));
        QTest::failOnWarning(QRegularExpression(u".*No such.*"_s));
    }

    void selectedOwnerAloneGetsControlActivity()
    {
        Setup setup;
        QVERIFY(setup.add(u"first"_s));
        QVERIFY(setup.add(u"second"_s));
        auto *controller = setup.services.controller();
        controller->select(u"first"_s);
        const auto first = setup.native.value(controller->selected());
        controller->select(u"second"_s);
        const auto second = setup.native.value(controller->selected());
        setup.services.browsing()->noteActivity();
        QCOMPARE(first->activities, 0);
        QCOMPARE(second->activities, 1);
        controller->select(u"first"_s);
        setup.services.browsing()->noteActivity();
        QCOMPARE(first->activities, 1);
        QCOMPARE(second->activities, 1);
        auto *window = setup.services.open();
        QVERIFY(window);
        QTest::keyClick(window, Qt::Key_Shift);
        QVERIFY(first->activities > 1);
        QCOMPARE(second->activities, 1);
    }

    void lossStaysWithItsProfileUntilFreshUnlock()
    {
        Setup setup;
        QVERIFY(setup.add(u"first"_s));
        QVERIFY(setup.add(u"second"_s));
        auto *controller = setup.services.controller();
        controller->select(u"first"_s);
        const auto first = controller->selected();
        emit setup.engine.profiles()->changesLost(first);
        QVERIFY(controller->changesLost());
        controller->select(u"second"_s);
        QVERIFY(!controller->changesLost());
        controller->select(u"first"_s);
        QVERIFY(controller->changesLost());
        auto *session = setup.services.sessions()->session(first);
        QVERIFY(session->lock(ProfileSession::LockReason::Trouble));
        setup.native.value(first)->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(session->state(), ProfileSession::State::Locked);
        QVERIFY(controller->changesLost());
        QString password = u"test password"_s;
        QVERIFY(session->unlock(Password::take(password)));
        QTRY_COMPARE(session->state(), ProfileSession::State::Unlocked);
        QVERIFY(!controller->changesLost());
    }

    void retiredWindowInputDoesNotCreditItsReplacement()
    {
        Setup setup;
        QVERIFY(setup.add(u"first"_s));
        auto *retired = setup.services.open();
        QVERIFY(retired);
        retired->hide();
        auto *current = setup.services.open();
        QVERIFY(current && current != retired);
        const auto profile = setup.native.value(setup.services.controller()->selected());
        const int before = profile->activities;
        QTest::keyClick(retired, Qt::Key_Shift);
        QCOMPARE(profile->activities, before);
        QTest::keyClick(current, Qt::Key_Shift);
        QVERIFY(profile->activities > before);
        delete retired;
    }

    void unfinishedWindowLockCanBeClosedWithoutAFalseAcknowledgement()
    {
        ProfileTimes times;
        times.lockPatience = 0ms;
        Setup setup(times);
        QVERIFY(setup.add(u"first"_s));
        QQuickWindow *window = setup.services.open();
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        const auto id = setup.services.controller()->selected();
        QVERIFY(!window->close());
        auto *closing = setup.services.browsing()->closing();
        QTRY_COMPARE(closing->phase(), ProfileClosing::Unfinished);
        QVERIFY(window->isVisible());
        QCOMPARE(setup.native.value(id)->lockTries, 0);
        auto *card = window->findChild<QObject *>(u"unfinishedProfileLock"_s);
        QVERIFY(card);
        QVERIFY(card->property("message").toString().contains(u"Locking is not finished"_s));
        QCOMPARE(setup.services.sessions()->session(id)->state(), ProfileSession::State::Locking);
        QSignalSpy finished(closing, &ProfileClosing::finished);
        QVERIFY(Window(window).press(u"Stay here"_s));
        QVERIFY(window->isVisible());
        QVERIFY(!window->close());
        QVERIFY(Window(window).press(u"Close"_s));
        QTRY_VERIFY(!window->isVisible());
        QCOMPARE(finished.size(), 0);
        QCOMPARE(setup.services.sessions()->session(id)->state(), ProfileSession::State::Locking);
        delete window;
    }

    void nativeSafetyLockRetiresOnlyItsOwnerWithoutConsent()
    {
        Setup setup;
        QVERIFY(setup.add(u"first"_s));
        QVERIFY(setup.add(u"second"_s));
        QVERIFY(setup.services.open());
        auto *controller = setup.services.controller();
        controller->select(u"first"_s);
        const auto first = controller->selected();
        auto *browsing = setup.services.browsing();
        QSignalSpy pages(browsing->closing(), &ProfileClosing::pagesRequested);
        const auto native = setup.native.value(first);
        native->state = ALLOY_PROFILE_LOCKED;
        native->handler->OnLocked(ALLOY_LOCK_IDLE, ALLOY_SETTINGS_OK);
        QTRY_COMPARE(setup.services.sessions()->session(first)->state(),
                     ProfileSession::State::Locked);
        QCOMPARE(browsing->rowCount(), 1);
        QCOMPARE(pages.size(), 0);
        QCOMPARE(setup.flushes.size(), size_t(0));
        QCOMPARE(controller->lockReason(), int(ProfileSession::LockReason::Idle));
        controller->select(u"second"_s);
        QVERIFY(!controller->isLocked());
    }

    void safetyRetirementSupersedesAnUnansweredFlush()
    {
        Setup setup;
        QVERIFY(setup.add(u"first"_s));
        auto *window = setup.services.open();
        QVERIFY(window);
        auto *controller = setup.services.controller();
        const auto id = controller->selected();
        controller->lock();
        QTRY_COMPARE(setup.flushes.size(), size_t(1));
        QCOMPARE(setup.services.browsing()->rowCount(), 0);
        auto *session = setup.services.sessions()->session(id);
        QVERIFY(session->lock(ProfileSession::LockReason::Sleep));
        QCOMPARE(setup.native.value(id)->lockTries, 1);
        setup.flushes.front()();
        QCOMPARE(setup.native.value(id)->lockTries, 1);
        setup.native.value(id)->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(session->state(), ProfileSession::State::Locked);
        QTRY_COMPARE(setup.services.browsing()->closing()->phase(), ProfileClosing::Idle);
        QCOMPARE(session->lockReason(), ProfileSession::LockReason::Sleep);
        QVERIFY(window->isVisible());
    }

    void joinedKidLockStillWaitsForGlobalCloseCommit()
    {
        Setup setup;
        QVERIFY(setup.add(u"first"_s));
        auto *window = setup.services.open();
        QVERIFY(window);
        QVERIFY(window->setProperty("managedClosing", true));
        auto *controller = setup.services.controller();
        const auto id = controller->selected();
        controller->lock();
        QTRY_COMPARE(setup.flushes.size(), size_t(1));
        QSignalSpy prepared(window, SIGNAL(closeReady()));
        QVERIFY(QMetaObject::invokeMethod(window, "prepareClose"));
        QCOMPARE(prepared.size(), 1);
        setup.flushes.front()();
        setup.native.value(id)->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(setup.services.browsing()->closing()->phase(), ProfileClosing::Idle);
        QVERIFY(window->isVisible());
        QVERIFY(QMetaObject::invokeMethod(window, "finishClose"));
        QVERIFY(!window->isVisible());
        delete window;
    }

    void closingWindowDrainsAcceptedDeletionBeforeFlushAndLock()
    {
        QList<bool> forgotten;
        Setup setup;
        QVERIFY(setup.add(u"Volcano"_s));
        auto *window = setup.services.open();
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        const auto id = setup.services.controller()->selected();
        const auto native = setup.native.value(id);
        native->holdDeletions = true;
        setup.engine.profiles()->forgetAll(id, [&](bool ok) { forgotten << ok; });
        QTRY_COMPARE(native->waitingDeletions.size(), 1u);
        QVERIFY(!window->close());
        QTRY_COMPARE(setup.services.browsing()->closing()->phase(), ProfileClosing::Locking);
        QCOMPARE(setup.services.browsing()->rowCount(), 0);
        QVERIFY(window->isVisible());
        QVERIFY(forgotten.isEmpty());
        QVERIFY(setup.flushes.empty());
        QCOMPARE(native->lockTries, 0);
        native->waitingDeletions.front()->OnComplete(ALLOY_SETTINGS_OK, false);
        QTRY_COMPARE(forgotten, QList<bool>{true});
        QTRY_COMPARE(setup.flushes.size(), 1u);
        QVERIFY(window->isVisible());
        setup.flushes.front()();
        QCOMPARE(native->lockTries, 1);
        QVERIFY(window->isVisible());
        native->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_VERIFY(!window->isVisible());
        QVERIFY(setup.services.sessions()->allLocked());
        delete window;
    }
};

QTEST_MAIN(TestProfileLocking)
#include "tst_profilelocking.moc"
