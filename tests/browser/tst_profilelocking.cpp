// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "alloyprofilebackend.h"
#include "downloadlist.h"
#include "savetarget.h"
#include "encryptedprofile.h"
#include "engine.h"
#include "fakealloyprofile.h"
#include "idtext.h"
#include "profilewindows.h"
#include "profilesettingseditor.h"
#include "siterecordsmodel.h"
#include "windowfortests.h"
#include "windowtabs.h"
#include "publicationfortests.h"
#include "testfiles.h"
#include <QSemaphore>
#include <QScopeGuard>
#include <QThreadPool>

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
    void lockCancelsHeldPublicationWithoutLateSavedResult()
    {
        QSemaphore entered, release;
        std::atomic_bool first = true;
        const auto unblock = qScopeGuard([&] {
            release.release();
            QThreadPool::globalInstance()->waitForDone();
            forcePublicationCopy = false;
        });
        forcePublicationCopy = true;
        Setup setup;
        QVERIFY(setup.add(u"first"_s));
        auto *window = setup.services.open();
        QVERIFY(window);
        QTRY_VERIFY(window->property("currentOwner").value<QObject *>());
        auto *owner = window->property("currentOwner").value<QObject *>();
        QVERIFY(owner);
        QTemporaryDir directory;
        auto *list = new DownloadList(QStringList{directory.path()}, owner, [&](qint64) {
            if (first.exchange(false)) {
                entered.release();
                release.acquire();
            }
        });
        QVERIFY(owner->setProperty("downloads", QVariant::fromValue(list)));
        auto target = std::get<SaveTarget>(SaveTarget::create(directory.path(), u"copy.bin"_s));
        const QString final = target.path();
        const QString staging = QFileInfo(target.workingPath()).absolutePath();
        QVERIFY(writeFile(target.workingPath(), QByteArray(4'000'000, 'x')));
        const auto id = list->add({.fileName = u"copy.bin"_s,
                                   .save = [final](const QString &, const QString &)
                                           -> std::variant<QString, SaveProblem> { return final; },
                                   .cancel = [] {}});
        list->save(id, u"copy.bin"_s, 0);
        list->publish(id, std::move(target));
        QTRY_VERIFY(entered.available() > 0);
        auto *controller = setup.services.controller();
        const auto profile = controller->selected();
        controller->lock();
        QTRY_VERIFY(Window(window).itemWith("text", u"Close this window?"_s));
        QCOMPARE(setup.native.value(profile)->lockTries, 0);
        QCOMPARE(list->saving(), 1);
        QVERIFY(Window(window).press(u"Close"_s));
        QTRY_COMPARE(setup.services.browsing()->rowCount(), 0);
        release.release();
        QTRY_VERIFY(!QFileInfo::exists(staging));
        QVERIFY(!QFileInfo::exists(final));
        QTRY_COMPARE(setup.flushes.size(), size_t(1));
        setup.flushes.front()();
        setup.native.value(profile)->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_VERIFY(setup.services.sessions()->allLocked());
        QVERIFY(window->isVisible());
        delete window;
    }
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
        QVERIFY(first);
        controller->select(u"second"_s);
        const auto second = setup.native.value(controller->selected());
        QVERIFY(second);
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

    void placesStayWithTheirUnlockAndRetireWhileHidden()
    {
        Setup setup;
        QVERIFY(setup.add(u"first"_s));
        QVERIFY(setup.add(u"second"_s));
        auto *controller = setup.services.controller();
        auto *browsing = setup.services.browsing();
        controller->select(u"first"_s);
        const QUuid first = controller->selected();
        const auto native = setup.native.value(first);
        QVERIFY(native);
        const auto row = browsing->index(browsing->selectedRow());
        const auto generation = row.data(ProfileBrowsers::GenerationRole).toString();
        QPointer<SiteRecordsModel> records =
                row.data(ProfileBrowsers::RecordsRole).value<SiteRecordsModel *>();
        QPointer<ProfileSettingsEditor> settings =
                row.data(ProfileBrowsers::SettingsRole).value<ProfileSettingsEditor *>();
        QVERIFY(records && settings);
        native->records = {new FakeSiteRecord("wikipedia.org", 0)};
        records->setActive(true);
        QTRY_COMPARE(records->rowCount(), 1);
        controller->select(u"second"_s);
        const auto secondRecords =
                browsing->index(browsing->selectedRow()).data(ProfileBrowsers::RecordsRole);
        controller->select(u"first"_s);
        QCOMPARE(browsing->index(browsing->selectedRow())
                         .data(ProfileBrowsers::RecordsRole)
                         .value<SiteRecordsModel *>(),
                 records.data());
        controller->select(u"second"_s);
        auto *session = setup.services.sessions()->session(first);
        QVERIFY(session->lock(ProfileSession::LockReason::Sleep));
        // Synchronous retirement, before deferred object destruction, even hidden.
        QVERIFY(records);
        QCOMPARE(records->rowCount(), 0);
        QVERIFY(!records->active());
        QVERIFY(!settings->available());
        records->setActive(true);
        QVERIFY(!records->active());
        QCOMPARE(browsing->index(browsing->selectedRow()).data(ProfileBrowsers::RecordsRole),
                 secondRecords);
        native->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(session->state(), ProfileSession::State::Locked);
        QTRY_VERIFY(!records && !settings);
        QString password = u"test password"_s;
        QVERIFY(session->unlock(Password::take(password)));
        QTRY_COMPARE(session->state(), ProfileSession::State::Unlocked);
        controller->select(u"first"_s);
        const auto fresh = browsing->index(browsing->selectedRow());
        QVERIFY(fresh.data(ProfileBrowsers::GenerationRole).toString() != generation);
        QVERIFY(fresh.data(ProfileBrowsers::RecordsRole).value<SiteRecordsModel *>());
        QVERIFY(fresh.data(ProfileBrowsers::SettingsRole).value<ProfileSettingsEditor *>());
    }

    void gracefulPlaceRetirementKeepsAcceptedDeletion()
    {
        Setup setup;
        QVERIFY(setup.add(u"first"_s));
        auto *browsing = setup.services.browsing();
        const auto id = setup.services.controller()->selected();
        const auto native = setup.native.value(id);
        QVERIFY(native);
        native->records = {new FakeSiteRecord("wikipedia.org", 0)};
        native->holdDeletions = true;
        const auto row = browsing->index(browsing->selectedRow());
        auto *records = row.data(ProfileBrowsers::RecordsRole).value<SiteRecordsModel *>();
        QVERIFY(records);
        records->refresh();
        QTRY_COMPARE(records->rowCount(), 1);
        records->forget(u"wikipedia.org"_s);
        QTRY_COMPARE(native->waitingDeletions.size(), 1u);
        browsing->retire(idToText(id), row.data(ProfileBrowsers::GenerationRole).toString());
        QCOMPARE(records->rowCount(), 0);
        QVERIFY(!records->active());
        QVERIFY(setup.services.sessions()->session(id)->lock(ProfileSession::LockReason::Kid));
        QVERIFY(setup.flushes.empty());
        QCOMPARE(native->lockTries, 0);
        native->waitingDeletions.front()->OnComplete(ALLOY_SETTINGS_OK, false);
        QTRY_COMPARE(setup.flushes.size(), 1u);
        setup.flushes.front()();
        QCOMPARE(native->lockTries, 1);
        native->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_VERIFY(setup.services.sessions()->allLocked());
    }

    void deletionAnswerOrdersKeepTheOriginalOwner_data()
    {
        QTest::addColumn<int>("order");
        QTest::newRow("at-once") << 0;
        QTest::newRow("after-page-closed") << 1;
        QTest::newRow("after-profile-switch") << 2;
        QTest::newRow("during-safety-lock") << 3;
    }

    void deletionAnswerOrdersKeepTheOriginalOwner()
    {
        QFETCH(int, order);
        Setup setup;
        QVERIFY(setup.add(u"first"_s));
        QVERIFY(setup.add(u"second"_s));
        auto *controller = setup.services.controller();
        auto *browsing = setup.services.browsing();
        controller->select(u"second"_s);
        const QUuid second = controller->selected();
        const auto secondNative = setup.native.value(second);
        QVERIFY(secondNative);
        auto *secondRecords = browsing->index(browsing->selectedRow())
                                      .data(ProfileBrowsers::RecordsRole)
                                      .value<SiteRecordsModel *>();
        secondNative->records = {new FakeSiteRecord("other.test", 0)};
        secondRecords->refresh();
        QTRY_COMPARE(secondRecords->rowCount(), 1);
        controller->select(u"first"_s);
        const QUuid first = controller->selected();
        QPointer<SiteRecordsModel> records = browsing->index(browsing->selectedRow())
                                                     .data(ProfileBrowsers::RecordsRole)
                                                     .value<SiteRecordsModel *>();
        auto native = setup.native.value(first);
        QVERIFY(native);
        native->records = {new FakeSiteRecord("wikipedia.org", 0)};
        native->holdDeletions = order != 0;
        native->holdListingsAfterDeletion = order == 0;
        records->refresh();
        QTRY_COMPARE(records->rowCount(), 1);
        QQuickWindow *window = setup.services.open();
        QVERIFY(window);
        QTRY_VERIFY(window->property("view").value<PageView *>());
        QPointer<WindowTabs> tabs = window->property("tabs").value<WindowTabs *>();
        QVERIFY(tabs);
        const auto oldTab = tabs->activeTab();
        QPointer<PageView> view = window->property("view").value<PageView *>();
        QSignalSpy closeWanted(tabs, &WindowTabs::windowCloseWanted);
        records->forget(u"wikipedia.org"_s);
        if (order == 0) {
            QTRY_COMPARE(records->progress(), 0);
            // The controlled fake does not mutate its catalogue on deletion.
            // Release the model's readback only with the committed empty list.
            native->records.clear();
            native->holdListings = false;
            native->answerListings(ALLOY_SETTINGS_OK);
        } else {
            QTRY_COMPARE(native->waitingDeletions.size(), 1u);
        }
        emit view->closed(false);
        if (order >= 2)
            controller->select(u"second"_s);
        if (order == 3) {
            QVERIFY(setup.services.sessions()->session(first)->lock(
                    ProfileSession::LockReason::Sleep));
            native->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
            QTRY_COMPARE(setup.services.sessions()->session(first)->state(),
                         ProfileSession::State::Locked);
        } else {
            QTRY_VERIFY(tabs && tabs->activeTab() != oldTab);
            QCOMPARE(tabs->rowCount(), 1);
            QCOMPARE(closeWanted.size(), 0);
        }
        if (order != 0) {
            if (order != 3)
                native->records.clear();
            native->waitingDeletions.front()->OnComplete(ALLOY_SETTINGS_OK, false);
        }
        if (order != 3) {
            QTRY_VERIFY(records && records->progress() == 0 && records->rowCount() == 0);
        } else {
            QVERIFY(!records || !records->active());
            QVERIFY(!tabs || tabs->rowCount() == 0);
        }
        QVERIFY(window->isVisible());
        QCOMPARE(secondRecords->rowCount(), 1);
        if (order >= 2)
            QCOMPARE(controller->selected(), second);
        else
            QCOMPARE(controller->selected(), first);
        delete window;
    }

    void lossStaysWithItsProfileUntilFreshUnlock()
    {
        Setup setup;
        QVERIFY(setup.add(u"first"_s));
        QVERIFY(setup.add(u"second"_s));
        auto *controller = setup.services.controller();
        controller->select(u"first"_s);
        const auto first = controller->selected();
        const auto native = setup.native.value(first);
        QVERIFY(native);
        emit setup.engine.profiles()->changesLost(first);
        QVERIFY(controller->changesLost());
        controller->select(u"second"_s);
        QVERIFY(!controller->changesLost());
        controller->select(u"first"_s);
        QVERIFY(controller->changesLost());
        auto *session = setup.services.sessions()->session(first);
        QVERIFY(session->lock(ProfileSession::LockReason::Trouble));
        native->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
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
        QVERIFY(profile);
        const int before = profile->activities;
        QTest::keyClick(retired, Qt::Key_Shift);
        QCOMPARE(profile->activities, before);
        QTest::keyClick(current, Qt::Key_Shift);
        QVERIFY(profile->activities > before);
        delete retired;
    }

    void savingAnExistingOfferRevokesPreparedProfileClosing()
    {
        Setup setup;
        QVERIFY(setup.add(u"first"_s));
        auto *window = setup.services.open();
        QVERIFY(window);
        QVERIFY(window->setProperty("managedClosing", true));
        auto *downloads = window->property("downloads").value<DownloadList *>();
        QVERIFY(downloads);
        const auto cancelled = std::make_shared<int>(0);
        const auto offer = downloads->add({
                .fileName = u"existing.bin"_s,
                .save = [](const QString &folder,
                           const QString &name) -> std::variant<QString, SaveProblem> {
                    return QDir(folder).filePath(name);
                },
                .cancel = [cancelled] { ++*cancelled; },
        });
        auto *closing = setup.services.browsing()->closing();
        auto *owner = window->property("currentOwner").value<QObject *>();
        QVERIFY(owner);
        QSignalSpy withdrawn(owner, SIGNAL(stayed(QString)));
        QVERIFY(withdrawn.isValid());
        QSignalSpy stayed(closing, &ProfileClosing::stayed);
        QVERIFY(QMetaObject::invokeMethod(window, "prepareClose"));
        QTRY_COMPARE(closing->phase(), ProfileClosing::Prepared);
        const QString round = closing->round();
        QVERIFY(!round.isEmpty());
        QCOMPARE(withdrawn.size(), 0);
        QCOMPARE(stayed.size(), 0);
        downloads->save(offer, u"existing.bin"_s, 0);
        QCOMPARE(closing->phase(), ProfileClosing::Idle);
        QCOMPARE(withdrawn.size(), 1);
        QCOMPARE(withdrawn.front().front().toString(), round);
        QCOMPARE(stayed.size(), 1);
        QCoreApplication::processEvents();
        QCOMPARE(closing->phase(), ProfileClosing::Idle);
        QCOMPARE(withdrawn.size(), 1);
        QCOMPARE(stayed.size(), 1);
        QCOMPARE(downloads->saving(), 1);
        QCOMPARE(*cancelled, 0);
        QVERIFY(setup.flushes.empty());
        QVERIFY(window->isVisible());
        QVERIFY(QMetaObject::invokeMethod(window, "prepareClose"));
        QTRY_VERIFY(Window(window).itemWith("text", u"Close this window?"_s));
        QCOMPARE(closing->phase(), ProfileClosing::Downloads);
        QVERIFY(Window(window).press(u"Stay here"_s));
        QTRY_COMPARE(closing->phase(), ProfileClosing::Idle);
        downloads->cancel(offer);
        QCOMPARE(*cancelled, 1);
        delete window;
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
        const auto native = setup.native.value(id);
        QVERIFY(native);
        QVERIFY(!window->close());
        auto *closing = setup.services.browsing()->closing();
        QTRY_COMPARE(closing->phase(), ProfileClosing::Unfinished);
        QVERIFY(window->isVisible());
        QCOMPARE(native->lockTries, 0);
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
        QVERIFY(native);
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

    void failedSleepReportsLossWithoutInventingCompletion()
    {
        Setup setup;
        QVERIFY(setup.add(u"first"_s));
        auto *window = setup.services.open();
        QVERIFY(window);
        auto *controller = setup.services.controller();
        const auto id = controller->selected();
        const auto native = setup.native.value(id);
        native->state = ALLOY_PROFILE_TRANSITION;
        native->handler->OnLocked(ALLOY_LOCK_SLEEP, ALLOY_SETTINGS_IO);
        auto *session = setup.services.sessions()->session(id);
        QTRY_COMPARE(session->state(), ProfileSession::State::Locking);
        QVERIFY(controller->changesLost());
        QVERIFY(!setup.services.sessions()->allLocked());
        native->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(session->state(), ProfileSession::State::Locked);
        QCOMPARE(controller->lockReason(), int(ProfileSession::LockReason::Sleep));
        QTRY_VERIFY(Window(window).itemWith("text", u"Locked when the computer went to sleep"_s));
        QTRY_VERIFY(Window(window).itemWith("text", u"The last changes could not be saved"_s));
    }

    void safetyRetirementSupersedesAnUnansweredFlush()
    {
        Setup setup;
        QVERIFY(setup.add(u"first"_s));
        auto *window = setup.services.open();
        QVERIFY(window);
        auto *controller = setup.services.controller();
        const auto id = controller->selected();
        const auto native = setup.native.value(id);
        QVERIFY(native);
        controller->lock();
        QTRY_COMPARE(setup.flushes.size(), size_t(1));
        QCOMPARE(setup.services.browsing()->rowCount(), 0);
        auto *session = setup.services.sessions()->session(id);
        QVERIFY(session->lock(ProfileSession::LockReason::Sleep));
        QCOMPARE(native->lockTries, 1);
        setup.flushes.front()();
        QCOMPARE(native->lockTries, 1);
        native->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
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
        const auto native = setup.native.value(id);
        QVERIFY(native);
        controller->lock();
        QTRY_COMPARE(setup.flushes.size(), size_t(1));
        QSignalSpy prepared(window, SIGNAL(closeReady()));
        QVERIFY(QMetaObject::invokeMethod(window, "prepareClose"));
        QCOMPARE(prepared.size(), 1);
        setup.flushes.front()();
        native->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(setup.services.browsing()->closing()->phase(), ProfileClosing::Idle);
        QVERIFY(window->isVisible());
        QVERIFY(QMetaObject::invokeMethod(window, "finishClose"));
        QVERIFY(!window->isVisible());
        delete window;
    }

    void turningAwaySavesCookiesOfOpenProfiles()
    {
        Setup setup;
        QVERIFY(setup.add(u"first"_s));
        const size_t before = setup.flushes.size();
        emit qGuiApp->applicationStateChanged(Qt::ApplicationActive);
        QCOMPARE(setup.flushes.size(), before);
        emit qGuiApp->applicationStateChanged(Qt::ApplicationInactive);
        QCOMPARE(setup.flushes.size(), before + 1);
        // Neither shown nor asked: that is all that happens.
        QVERIFY(!setup.services.controller()->isLocked());
    }

    // Nothing may stay unlocked behind a closed window.
    void windowWaitsForProfilesOutsideOfItsLock_data()
    {
        QTest::addColumn<bool>("unlockedMeanwhile");
        QTest::addColumn<bool>("managed");
        for (const bool managed : {false, true}) {
            const char *who = managed ? "with other windows" : "alone";
            QTest::addRow("unlocked meanwhile, %s", who) << true << managed;
            QTest::addRow("open all the time, %s", who) << false << managed;
        }
    }

    void windowWaitsForProfilesOutsideOfItsLock()
    {
        QFETCH(bool, unlockedMeanwhile);
        QFETCH(bool, managed);
        Setup setup;
        QVERIFY(setup.add(u"first"_s));
        QVERIFY(setup.add(u"second"_s));
        auto *window = setup.services.open();
        QVERIFY(window);
        QVERIFY(window->setProperty("managedClosing", managed));
        auto *controller = setup.services.controller();
        auto *closing = setup.services.browsing()->closing();
        const auto lockSelected = [&](size_t flushes) {
            controller->lock();
            return QTest::qWaitFor([&] { return setup.flushes.size() == flushes; });
        };
        const auto finishLock = [&](const QUuid &id) {
            setup.flushes.back()();
            setup.native.value(id)->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
            return QTest::qWaitFor([&] {
                return setup.services.sessions()->session(id)->state()
                        == ProfileSession::State::Locked;
            });
        };
        controller->select(u"second"_s);
        const QUuid second = controller->selected();
        size_t flushes = 0;
        if (unlockedMeanwhile) {
            QVERIFY(lockSelected(++flushes));
            QVERIFY(finishLock(second));
            QTRY_COMPARE(closing->phase(), ProfileClosing::Idle);
        }
        controller->select(u"first"_s);
        const QUuid first = controller->selected();
        QVERIFY(lockSelected(++flushes));
        QSignalSpy ready(window, SIGNAL(closeReady()));
        QVERIFY(QMetaObject::invokeMethod(window, "prepareClose"));
        if (managed) {
            QCOMPARE(ready.size(), 1);
            QVERIFY(QMetaObject::invokeMethod(window, "finishClose"));
        }
        if (unlockedMeanwhile) {
            QString text = u"test password"_s;
            auto *session = setup.services.sessions()->session(second);
            QVERIFY(session->unlock(Password::take(text)));
            QTRY_COMPARE(session->state(), ProfileSession::State::Unlocked);
        }
        QVERIFY(finishLock(first));
        // The window's own round for the other one.
        ++flushes;
        QTRY_COMPARE(setup.flushes.size(), flushes);
        QVERIFY(window->isVisible());
        QVERIFY(finishLock(second));
        QTRY_VERIFY(!window->isVisible());
        QVERIFY(setup.services.sessions()->allLocked());
        // Whoever closes several windows has been told once.
        QCOMPARE(ready.size(), managed ? 1 : 0);
        delete window;
    }

    void closingAnywayLocksWhatWasUnlockedMeanwhile()
    {
        ProfileTimes times;
        times.lockPatience = 0ms;
        Setup setup(times);
        QVERIFY(setup.add(u"first"_s));
        QVERIFY(setup.add(u"second"_s));
        auto *window = setup.services.open();
        QVERIFY(window);
        auto *controller = setup.services.controller();
        controller->select(u"second"_s);
        const QUuid second = controller->selected();
        controller->select(u"first"_s);
        controller->lock();
        auto *closing = setup.services.browsing()->closing();
        QTRY_COMPARE(closing->phase(), ProfileClosing::Unfinished);
        QVERIFY(QMetaObject::invokeMethod(window, "prepareClose"));
        QCOMPARE(setup.services.sessions()->session(second)->state(),
                 ProfileSession::State::Unlocked);
        closing->abandon();
        QTRY_VERIFY(!window->isVisible());
        QVERIFY(setup.services.sessions()->session(second)->state()
                != ProfileSession::State::Unlocked);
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
        QVERIFY(native);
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
