// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "alloyprofilebackend.h"
#include "downloadlist.h"
#include "savetarget.h"
#include "encryptedprofile.h"
#include "engine.h"
#include "fakealloyprofile.h"
#include "idtext.h"
#include "browserwindows.h"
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
        result.makeContext = [](CefRefPtr<AlloyProfile>, AlloyCalls::Sites, AlloyCalls::ContextReady ready) {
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
          windows(&engine, directory.path())
    {
        engine.profiles()->start();
        opened = windows.open();
    }

    ~Setup()
    {
        windows.sessions()->lockAll(ProfileSession::LockReason::Sleep);
        for (const auto &profile : native)
            profile->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QCoreApplication::processEvents();
    }

    // One that is open in the window, and selected there.
    bool add(const QString &handle)
    {
        auto &registry = sessions()->registry();
        const auto id = registry.prepareNew();
        if (!id || !QDir().mkpath(registry.folderOf(*id)))
            return false;
        native[*id] = new FakeAlloyProfile;
        if (registry.add(*id, handle) != RegistryResult::Done)
            return false;
        entries()->select(EntryKind::Profile, *id);
        return unlock(*id);
    }
    bool unlock(const QUuid &id)
    {
        QString text = u"test password"_s;
        if (!sessions()->session(id)->unlock(Password::take(text)))
            return false;
        windows.holders()->expect(entries()->window(), id);
        return QTest::qWaitFor([&] { return entries()->selectedEntry() != 0; });
    }
    void finishLock(const QUuid &id)
    {
        flushes.back()();
        native.value(id)->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
    }

    ProfileSessions *sessions() { return windows.sessions(); }
    ProfileSession::State state(const QUuid &id) { return sessions()->session(id)->state(); }
    EntryClosing *closing() { return windows.closing(); }
    WindowEntries *entries() const { return opened->entries(); }
    ProfilesController *controller() const { return opened->controller(); }
    QQuickWindow *window() const { return opened->window(); }
    // How many profiles are open in the window.
    int openCount() const { return entries()->rowCount() - 1; }
    SiteRecordsModel *records() { return windows.holders()->recordsOf(entries()->selectedEntry()); }
    ProfileSettingsEditor *settings()
    {
        return windows.holders()->settingsOf(entries()->profileId());
    }
    // As the button in the row does it.
    void closeSelected() { closing()->closeEntry(entries()->selectedEntry()); }
    void select(const QUuid &id) { entries()->select(EntryKind::Profile, id); }

    QTemporaryDir directory;
    QHash<QUuid, CefRefPtr<FakeAlloyProfile>> native;
    std::vector<std::function<void()>> flushes;
    Engine engine;
    BrowserWindows windows;
    QPointer<BrowserWindow> opened;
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
        QQuickWindow *window = setup.window();
        QObject *owner = shownOwner(window);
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
        const QUuid profile = setup.entries()->profile();
        setup.closeSelected();
        QTRY_VERIFY(Window(window).itemWith("text", u"Close now?"_s));
        QCOMPARE(setup.native.value(profile)->lockTries, 0);
        QCOMPARE(list->saving(), 1);
        QVERIFY(Window(window).press(u"Close"_s));
        QTRY_COMPARE(setup.openCount(), 0);
        release.release();
        QTRY_VERIFY(!QFileInfo::exists(staging));
        QVERIFY(!QFileInfo::exists(final));
        QTRY_COMPARE(setup.flushes.size(), size_t(1));
        setup.flushes.front()();
        setup.native.value(profile)->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_VERIFY(setup.sessions()->allLocked());
        QVERIFY(window->isVisible());
    }

    // Use of any window counts, but only for what is selected there.
    void selectedProfileAloneGetsActivity()
    {
        Setup setup;
        QVERIFY(setup.add(u"first"_s));
        const QUuid firstId = setup.entries()->profile();
        QVERIFY(setup.add(u"second"_s));
        const QUuid secondId = setup.entries()->profile();
        const auto first = setup.native.value(firstId);
        const auto second = setup.native.value(secondId);
        QVERIFY(first && second);
        const auto press = [](const BrowserWindow *window) {
            QTest::keyClick(window->window(), Qt::Key_Shift);
        };
        int before = second->activities;
        const int never = first->activities;
        press(setup.opened);
        QVERIFY(second->activities > before);
        QCOMPARE(first->activities, never);
        BrowserWindow *other = setup.windows.open(EntryKind::Profile, firstId);
        QVERIFY(other && other->entries()->selectedEntry());
        before = second->activities;
        press(other);
        QVERIFY(first->activities > never);
        QCOMPARE(second->activities, before);
        const int once = first->activities;
        other->entries()->selectGuest();
        press(other);
        QCOMPARE(first->activities, once);
        QCOMPARE(second->activities, before);
    }

    void placesStayWithTheirUnlockAndRetireWhileHidden()
    {
        Setup setup;
        QVERIFY(setup.add(u"first"_s));
        const QUuid first = setup.entries()->profile();
        QVERIFY(setup.add(u"second"_s));
        const QUuid second = setup.entries()->profile();
        setup.select(first);
        const auto native = setup.native.value(first);
        QVERIFY(native);
        const EntryId entry = setup.entries()->selectedEntry();
        QPointer<SiteRecordsModel> records = setup.records();
        QPointer<ProfileSettingsEditor> settings = setup.settings();
        QVERIFY(records && settings);
        native->records = {new FakeSiteRecord("wikipedia.org", 0)};
        records->setActive(true);
        QTRY_COMPARE(records->rowCount(), 1);
        setup.select(second);
        const auto *secondRecords = setup.records();
        setup.select(first);
        QCOMPARE(setup.records(), records.data());
        setup.select(second);
        auto *session = setup.sessions()->session(first);
        QVERIFY(session->lock(ProfileSession::LockReason::Sleep));
        // Synchronous retirement, before deferred object destruction, even hidden.
        QVERIFY(records);
        QCOMPARE(records->rowCount(), 0);
        QVERIFY(!records->active());
        QVERIFY(!settings->available());
        records->setActive(true);
        QVERIFY(!records->active());
        QCOMPARE(setup.records(), secondRecords);
        native->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(session->state(), ProfileSession::State::Locked);
        QTRY_VERIFY(!records && !settings);
        setup.select(first);
        QVERIFY(setup.unlock(first));
        QVERIFY(setup.entries()->selectedEntry() != entry);
        QVERIFY(setup.records() && setup.settings());
    }

    void gracefulPlaceRetirementKeepsAcceptedDeletion()
    {
        Setup setup;
        QVERIFY(setup.add(u"first"_s));
        const QUuid id = setup.entries()->profile();
        const auto native = setup.native.value(id);
        QVERIFY(native);
        native->records = {new FakeSiteRecord("wikipedia.org", 0)};
        native->holdDeletions = true;
        const QPointer<SiteRecordsModel> records = setup.records();
        QVERIFY(records);
        records->refresh();
        QTRY_COMPARE(records->rowCount(), 1);
        records->forget(u"wikipedia.org"_s);
        QTRY_COMPARE(native->waitingDeletions.size(), 1u);
        setup.closeSelected();
        QTRY_COMPARE(setup.state(id), ProfileSession::State::Locking);
        QVERIFY(!records || (records->rowCount() == 0 && !records->active()));
        QVERIFY(setup.flushes.empty());
        QCOMPARE(native->lockTries, 0);
        native->waitingDeletions.front()->OnComplete(ALLOY_SETTINGS_OK, false);
        QTRY_COMPARE(setup.flushes.size(), 1u);
        setup.flushes.front()();
        QCOMPARE(native->lockTries, 1);
        native->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_VERIFY(setup.sessions()->allLocked());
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
        const QUuid first = setup.entries()->profile();
        QVERIFY(setup.add(u"second"_s));
        const QUuid second = setup.entries()->profile();
        const auto secondNative = setup.native.value(second);
        QVERIFY(secondNative);
        auto *secondRecords = setup.records();
        secondNative->records = {new FakeSiteRecord("other.test", 0)};
        secondRecords->refresh();
        QTRY_COMPARE(secondRecords->rowCount(), 1);
        setup.select(first);
        QPointer<SiteRecordsModel> records = setup.records();
        auto native = setup.native.value(first);
        QVERIFY(native);
        native->records = {new FakeSiteRecord("wikipedia.org", 0)};
        native->holdDeletions = order != 0;
        native->holdListingsAfterDeletion = order == 0;
        records->refresh();
        QTRY_COMPARE(records->rowCount(), 1);
        QQuickWindow *window = setup.window();
        QPointer<WindowTabs> tabs = window->property("tabs").value<WindowTabs *>();
        QVERIFY(tabs);
        const auto oldTab = tabs->activeTab();
        QPointer<PageView> view = window->property("view").value<PageView *>();
        QVERIFY(view);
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
            setup.select(second);
        if (order == 3) {
            QVERIFY(setup.sessions()->session(first)->lock(ProfileSession::LockReason::Sleep));
            native->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
            QTRY_COMPARE(setup.state(first), ProfileSession::State::Locked);
        } else {
            QTRY_VERIFY(tabs && tabs->activeTab() != oldTab);
            QCOMPARE(tabs->rowCount(), 1);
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
        QCOMPARE(setup.entries()->profile(), order >= 2 ? second : first);
    }

    void lossStaysWithItsProfileUntilFreshUnlock()
    {
        Setup setup;
        QVERIFY(setup.add(u"first"_s));
        const QUuid first = setup.entries()->profile();
        QVERIFY(setup.add(u"second"_s));
        const QUuid second = setup.entries()->profile();
        auto *controller = setup.controller();
        setup.select(first);
        const auto native = setup.native.value(first);
        QVERIFY(native);
        emit setup.engine.profiles()->changesLost(first);
        QVERIFY(controller->changesLost());
        setup.select(second);
        QVERIFY(!controller->changesLost());
        setup.select(first);
        QVERIFY(controller->changesLost());
        auto *session = setup.sessions()->session(first);
        QVERIFY(session->lock(ProfileSession::LockReason::Trouble));
        native->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(session->state(), ProfileSession::State::Locked);
        QVERIFY(controller->changesLost());
        QVERIFY(setup.unlock(first));
        QVERIFY(!controller->changesLost());
    }

    void savingAnExistingOfferTakesTheAgreementBack()
    {
        Setup setup;
        QVERIFY(setup.add(u"first"_s));
        QQuickWindow *window = setup.window();
        auto *downloads = window->property("downloads").value<DownloadList *>();
        QVERIFY(downloads);
        const auto cancelled = std::make_shared<int>(0);
        const auto add = [&](DownloadList *list, const QString &name) {
            return list->add({
                    .fileName = name,
                    .save = [](const QString &folder,
                               const QString &file) -> std::variant<QString, SaveProblem> {
                        return QDir(folder).filePath(file);
                    },
                    .cancel = [cancelled] { ++*cancelled; },
            });
        };
        const auto offer = add(downloads, u"existing.bin"_s);
        // Another window is asked later, so this one has agreed and waits.
        BrowserWindow *other = setup.windows.open();
        QVERIFY(other);
        auto *others = other->window()->property("downloads").value<DownloadList *>();
        QVERIFY(others);
        others->save(add(others, u"other.bin"_s), u"other.bin"_s, 0);
        QObject *owner = shownOwner(window);
        QSignalSpy agreed(owner, SIGNAL(downloadsReady(QString)));
        QSignalSpy withdrawn(owner, SIGNAL(stayed(QString)));
        QSignalSpy stayed(setup.closing(), &EntryClosing::stayed);
        // As if the kid was in the first one, whatever the desktop says.
        QObject::disconnect(qGuiApp, &QGuiApplication::focusWindowChanged, &setup.windows, nullptr);
        setup.closing()->noteUsed(setup.entries()->window());
        setup.closing()->quit();
        QTRY_COMPARE(agreed.size(), 1);
        QTRY_VERIFY(Window(other->window()).itemWith("text", u"Close now?"_s));
        const QString round = agreed.front().front().toString();
        QCOMPARE(withdrawn.size(), 0);
        downloads->save(offer, u"existing.bin"_s, 0);
        QVERIFY(!setup.closing()->isAsking());
        QCoreApplication::processEvents();
        QCOMPARE(withdrawn.size(), 1);
        QCOMPARE(withdrawn.front().front().toString(), round);
        QCOMPARE(stayed.size(), 1);
        QCOMPARE(downloads->saving(), 1);
        QCOMPARE(*cancelled, 0);
        QVERIFY(setup.flushes.empty());
        QVERIFY(window->isVisible());
        window->close();
        QTRY_VERIFY(Window(window).itemWith("text", u"Close now?"_s));
        QVERIFY(Window(window).press(u"Stay here"_s));
        QTRY_VERIFY(!setup.closing()->isAsking());
        QCOMPARE(*cancelled, 0);
    }

    void unfinishedWindowLockCanBeClosedWithoutAFalseAcknowledgement()
    {
        ProfileTimes times;
        times.lockPatience = 0ms;
        Setup setup(times);
        QVERIFY(setup.add(u"first"_s));
        const QPointer<QQuickWindow> window = setup.window();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        const QUuid id = setup.entries()->profile();
        const auto native = setup.native.value(id);
        QVERIFY(native);
        QSignalSpy unfinished(setup.closing(), &EntryClosing::unfinished);
        QVERIFY(!window->close());
        QTRY_COMPARE(unfinished.size(), 1);
        QVERIFY(window->isVisible());
        QCOMPARE(native->lockTries, 0);
        const auto card = [&] {
            return Window(window).itemWith("objectName", u"unfinishedProfileLock"_s);
        };
        QTRY_VERIFY(card());
        QVERIFY(card()->property("message").toString().contains(u"Locking is not finished"_s));
        QCOMPARE(setup.state(id), ProfileSession::State::Locking);
        QVERIFY(Window(window).press(u"Stay here"_s));
        QTRY_VERIFY(!card());
        QVERIFY(window->isVisible());
        // It says so on the page as well, and that is where locking is tried again.
        QVERIFY(Window(window).button(u"Lock it again"_s));
        QVERIFY(!window->close());
        QTRY_VERIFY(card());
        QVERIFY(Window(window).press(u"Close"_s));
        QTRY_VERIFY(!window);
        QCOMPARE(setup.state(id), ProfileSession::State::Locking);
    }

    void nativeSafetyLockRetiresOnlyItsOwnerWithoutConsent()
    {
        Setup setup;
        QVERIFY(setup.add(u"first"_s));
        const QUuid first = setup.entries()->profile();
        QVERIFY(setup.add(u"second"_s));
        const QUuid second = setup.entries()->profile();
        setup.select(first);
        BrowserWindow *other = setup.windows.open(EntryKind::Profile, first);
        QVERIFY(other && other->entries()->selectedEntry());
        QSignalSpy pages(setup.closing(), &EntryClosing::pagesRequested);
        const auto native = setup.native.value(first);
        QVERIFY(native);
        native->state = ALLOY_PROFILE_LOCKED;
        native->handler->OnLocked(ALLOY_LOCK_IDLE, ALLOY_SETTINGS_OK);
        QTRY_COMPARE(setup.state(first), ProfileSession::State::Locked);
        QCOMPARE(setup.openCount(), 1);
        // In all windows.
        QCOMPARE(other->entries()->selectedEntry(), 0);
        QCOMPARE(pages.size(), 0);
        QCOMPARE(setup.flushes.size(), size_t(0));
        QCOMPARE(setup.controller()->lockReason(), int(ProfileSession::LockReason::Idle));
        setup.select(second);
        QVERIFY(!setup.controller()->isLocked());
    }

    void failedSleepReportsLossWithoutInventingCompletion()
    {
        Setup setup;
        QVERIFY(setup.add(u"first"_s));
        QQuickWindow *window = setup.window();
        auto *controller = setup.controller();
        const QUuid id = setup.entries()->profile();
        const auto native = setup.native.value(id);
        native->state = ALLOY_PROFILE_TRANSITION;
        native->handler->OnLocked(ALLOY_LOCK_SLEEP, ALLOY_SETTINGS_IO);
        QTRY_COMPARE(setup.state(id), ProfileSession::State::Locking);
        QVERIFY(controller->changesLost());
        QVERIFY(!setup.sessions()->allLocked());
        native->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(setup.state(id), ProfileSession::State::Locked);
        QCOMPARE(controller->lockReason(), int(ProfileSession::LockReason::Sleep));
        QTRY_VERIFY(Window(window).itemWith("text", u"Locked when the computer went to sleep"_s));
        QTRY_VERIFY(Window(window).itemWith("text", u"The last changes could not be saved"_s));
    }

    void safetyRetirementSupersedesAnUnansweredFlush()
    {
        Setup setup;
        QVERIFY(setup.add(u"first"_s));
        const QUuid id = setup.entries()->profile();
        const auto native = setup.native.value(id);
        QVERIFY(native);
        setup.closeSelected();
        QTRY_COMPARE(setup.flushes.size(), size_t(1));
        QCOMPARE(setup.openCount(), 0);
        auto *session = setup.sessions()->session(id);
        QVERIFY(session->lock(ProfileSession::LockReason::Sleep));
        QCOMPARE(native->lockTries, 1);
        setup.flushes.front()();
        QCOMPARE(native->lockTries, 1);
        native->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(session->state(), ProfileSession::State::Locked);
        QVERIFY(!setup.closing()->isAsking());
        QCOMPARE(session->lockReason(), ProfileSession::LockReason::Sleep);
        QVERIFY(setup.window()->isVisible());
    }

    // A kid closed the profile, and closes the window before that is finished.
    void windowWaitsForALockThatHasBegun()
    {
        Setup setup;
        QVERIFY(setup.add(u"first"_s));
        const QUuid id = setup.entries()->profile();
        const QPointer<QQuickWindow> window = setup.window();
        setup.closeSelected();
        QTRY_COMPARE(setup.flushes.size(), size_t(1));
        QVERIFY(!window->close());
        QTest::qWait(100);
        QVERIFY(window && window->isVisible());
        setup.finishLock(id);
        QTRY_VERIFY(!window);
        QVERIFY(setup.sessions()->allLocked());
        QCOMPARE(setup.flushes.size(), size_t(1));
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
        QVERIFY(!setup.controller()->isLocked());
    }

    // Nothing may stay unlocked behind a closed window.
    void windowWaitsForProfilesOutsideOfItsLock_data()
    {
        QTest::addColumn<bool>("unlockedMeanwhile");
        QTest::addColumn<bool>("quits");
        for (const bool quits : {false, true}) {
            const char *how = quits ? "quitting" : "closing";
            QTest::addRow("unlocked meanwhile, %s", how) << true << quits;
            QTest::addRow("open all the time, %s", how) << false << quits;
        }
    }

    void windowWaitsForProfilesOutsideOfItsLock()
    {
        QFETCH(bool, unlockedMeanwhile);
        QFETCH(bool, quits);
        Setup setup;
        QVERIFY(setup.add(u"first"_s));
        const QUuid first = setup.entries()->profile();
        QVERIFY(setup.add(u"second"_s));
        const QUuid second = setup.entries()->profile();
        const QPointer<QQuickWindow> window = setup.window();
        QSignalSpy closed(setup.closing(), &EntryClosing::windowClosed);
        size_t flushes = 0;
        if (unlockedMeanwhile) {
            setup.closeSelected();
            ++flushes;
            QTRY_COMPARE(setup.flushes.size(), flushes);
            setup.finishLock(second);
            QTRY_COMPARE(setup.state(second), ProfileSession::State::Locked);
        }
        setup.select(first);
        setup.closeSelected();
        ++flushes;
        QTRY_COMPARE(setup.flushes.size(), flushes);
        if (unlockedMeanwhile) {
            setup.select(second);
            QVERIFY(setup.unlock(second));
        }
        if (quits)
            setup.windows.quit();
        else
            window->close();
        // It is asked for the other one, too, and that is locked as well.
        ++flushes;
        QTRY_COMPARE(setup.flushes.size(), flushes);
        QTRY_COMPARE(setup.state(second), ProfileSession::State::Locking);
        setup.flushes.at(flushes - 2)();
        setup.native.value(first)->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QTRY_COMPARE(setup.state(first), ProfileSession::State::Locked);
        QTest::qWait(50);
        QVERIFY(window && window->isVisible());
        QCOMPARE(closed.size(), 0);
        setup.finishLock(second);
        QTRY_VERIFY(!window);
        QVERIFY(setup.sessions()->allLocked());
        QCOMPARE(closed.size(), 1);
    }

    void closingAnywayLeavesNothingUnlocked()
    {
        ProfileTimes times;
        times.lockPatience = 0ms;
        Setup setup(times);
        QVERIFY(setup.add(u"first"_s));
        const QUuid first = setup.entries()->profile();
        QVERIFY(setup.add(u"second"_s));
        const QUuid second = setup.entries()->profile();
        const QPointer<QQuickWindow> window = setup.window();
        setup.select(first);
        setup.closeSelected();
        QTRY_COMPARE(setup.state(first), ProfileSession::State::Locking);
        QCOMPARE(setup.state(second), ProfileSession::State::Unlocked);
        QSignalSpy unfinished(setup.closing(), &EntryClosing::unfinished);
        window->close();
        QTRY_VERIFY(!unfinished.isEmpty());
        setup.closing()->closeAnyway();
        QTRY_VERIFY(!window);
        QVERIFY(setup.state(second) != ProfileSession::State::Unlocked);
    }

    // The place in the bar doesn't look locked, and leads to the page to try again.
    void failedLockShowsInTheBar()
    {
        ProfileTimes times;
        times.lockPatience = 0ms;
        Setup setup(times);
        QVERIFY(setup.add(u"first"_s));
        const QUuid first = setup.entries()->profile();
        const Window shown(setup.window());
        setup.closeSelected();
        QTRY_COMPARE(setup.entries()->kind(), WindowEntries::NoProfile);
        const auto place = [&] { return shown.button(u"first"_s); };
        QTRY_COMPARE(place()->property("tip").toString(), u"first, not locked yet"_s);
        QVERIFY(!place()->property("secured").toBool());
        QTest::qWait(100);
        // Nothing comes to the front by itself.
        QCOMPARE(setup.entries()->kind(), WindowEntries::NoProfile);
        shown.click(place());
        QTRY_COMPARE(setup.entries()->profile(), first);
        QQuickItem *again = nullptr;
        QTRY_VERIFY((again = shown.button(u"Lock it again"_s)));
        QCOMPARE(setup.state(first), ProfileSession::State::Locking);
    }

    void closingWindowDrainsAcceptedDeletionBeforeFlushAndLock()
    {
        QList<bool> forgotten;
        Setup setup;
        QVERIFY(setup.add(u"Volcano"_s));
        const QPointer<QQuickWindow> window = setup.window();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        const QUuid id = setup.entries()->profile();
        const auto native = setup.native.value(id);
        QVERIFY(native);
        native->holdDeletions = true;
        setup.engine.profiles()->forgetAll(id, [&](bool ok) { forgotten << ok; });
        QTRY_COMPARE(native->waitingDeletions.size(), 1u);
        QVERIFY(!window->close());
        QTRY_COMPARE(setup.state(id), ProfileSession::State::Locking);
        QCOMPARE(setup.openCount(), 0);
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
        QTRY_VERIFY(!window);
        QVERIFY(setup.sessions()->allLocked());
    }
};

QTEST_MAIN(TestProfileLocking)
#include "tst_profilelocking.moc"
