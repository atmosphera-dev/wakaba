// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "browserfortests.h"
#include "alloyprofilebackend.h"
#include "encryptedprofile.h"
#include "contexts_p.h"
#include "fakealloyprofile.h"
#include "idtext.h"
#include "pageview.h"
#include "profilepagepatience.h"
#include "browserwindows.h"
#include "profilesettingseditor.h"
#include "siterecordsmodel.h"

#include <QTemporaryDir>
#include <QImage>
#include <QProcess>
#include <QThreadPool>
#include <QQmlProperty>

#include <functional>
#include <utility>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

class ContextGate
{
public:
    void holdNext() { m_hold = true; }
    bool waiting() const { return bool(m_pending); }
    void submit(std::function<void()> make)
    {
        if (std::exchange(m_hold, false)) {
            Q_ASSERT(!m_pending);
            m_pending = std::move(make);
        } else {
            make();
        }
    }
    void release()
    {
        if (auto make = std::exchange(m_pending, {}))
            make();
    }

private:
    bool m_hold = false;
    std::function<void()> m_pending;
};

// Matches the profile probe's native-I/O wait on the shared headless guest.
// This is a hanging-test timeout, not a page-speed assertion.
constexpr int profilePatience = 60000;

Password password()
{
    QString text = u"only a test password"_s;
    return Password::take(text);
}

QQuickItem *findText(QQuickItem *item, const QString &text)
{
    if (item->isVisible() && item->property("text").toString() == text)
        return item;
    for (QQuickItem *child : item->childItems()) {
        if (auto *found = findText(child, text))
            return found;
    }
    return nullptr;
}

QQuickItem *findControl(QQuickItem *item, const QString &name)
{
    if (item->isVisible() && item->metaObject()->indexOfSignal("clicked()") >= 0
        && QQmlProperty(item, u"Accessible.name"_s, qmlContext(item)).read().toString() == name)
        return item;
    for (QQuickItem *child : item->childItems()) {
        if (auto *found = findControl(child, name))
            return found;
    }
    return nullptr;
}

QQuickItem *findAccessibleText(QQuickItem *item, const QString &words)
{
    if (item->isVisible()
        && QQmlProperty(item, u"Accessible.name"_s, qmlContext(item)).read().toString() == words)
        return item;
    for (QQuickItem *child : item->childItems()) {
        if (auto *found = findAccessibleText(child, words))
            return found;
    }
    return nullptr;
}

} // namespace

class TestRecordsPages : public QObject
{
    Q_OBJECT

public:
    TestRecordsPages(Engine &engine, CefRefPtr<AlloyProfile> &native, ContextGate &contextGate)
        : m_engine(engine), m_native(native), m_contextGate(contextGate)
    {
    }

private:
    Engine &m_engine;
    CefRefPtr<AlloyProfile> &m_native;
    ContextGate &m_contextGate;
    PageServer m_server;
    QTemporaryDir m_home;
    QUuid m_id;
    QSet<QUuid> m_pagesWaited;
    QString m_folder;
    std::unique_ptr<SiteRecordsModel> m_records;
    std::unique_ptr<ProfileSettingsEditor> m_settings;
    std::unique_ptr<QQmlApplicationEngine> m_qml;
    QQuickWindow *m_window = nullptr;
    std::unique_ptr<QQuickWindow> m_browsing;
    PageView *m_page = nullptr;
    QMetaObject::Connection m_retirement;

    bool openPage(const QString &query)
    {
        if (!m_browsing) {
            m_browsing = std::make_unique<QQuickWindow>();
            m_browsing->resize(400, 300);
            m_page = new PageView(m_browsing->contentItem());
            m_page->setSize({400, 300});
            m_page->setContext(m_engine.profiles()->context(m_id));
            m_page->setAwake(true);
            m_browsing->show();
        }
        m_page->open(m_server.address(u"cookies.html?"_s + query));
        const bool arrived = waitFor(
                [&] {
                    return !m_server.said().isEmpty() && m_server.said().last().startsWith(query);
                },
                qMax(profilePatience, profilePagePatience(m_pagesWaited, m_id, patience)));
        if (!arrived) {
            qWarning() << "Page did not report" << query << "ready"
                       << (m_page->context() && m_page->context()->isReady()) << "address"
                       << m_page->shownAddress() << "loading" << m_page->isLoading() << "own"
                       << m_page->isOwnPage() << "requests" << m_server.requests() << "said"
                       << m_server.said();
        }
        return arrived;
    }

    void closePages()
    {
        m_page = nullptr;
        m_browsing.reset();
    }

    bool lock()
    {
        closePages();
        QObject observation;
        const auto confirmed = std::make_shared<bool>(false);
        connect(m_engine.profiles(), &AlloyProfileBackend::lockedByItself, &observation,
                [confirmed, id = m_id](const QUuid &profile, ProfileSession::LockReason reason) {
                    if (profile == id && reason == ProfileSession::LockReason::None)
                        *confirmed = true;
                });
        m_engine.profiles()->lock(m_folder, [confirmed](bool ok) {
            if (ok)
                *confirmed = true;
        });
        // A slow native commit can outlive the backend's honest "unfinished"
        // answer. Observe this same request finishing, without asking again.
        return waitFor([&] { return *confirmed; }, profilePatience);
    }

    bool unlock(const QString &folder)
    {
        const auto answer = std::make_shared<std::optional<bool>>();
        m_engine.profiles()->unlock(folder, password(), [answer](bool ok) { *answer = ok; });
        return waitFor([&] { return answer->has_value(); }, profilePatience) && **answer;
    }

    bool triggerSystemLock(const QString &trigger)
    {
        QProcess command;
        command.start(u"dbus-send"_s,
                      {u"--session"_s, u"--print-reply"_s, u"--dest=org.alloy.AutoLockFixture"_s,
                       u"/org/alloy/Test"_s, u"org.alloy.AutoLockFixture.Trigger"_s,
                       u"string:"_s + trigger});
        return command.waitForFinished() && command.exitCode() == 0;
    }

    void bindPages()
    {
        auto *backend = m_engine.profiles();
        m_records = std::make_unique<SiteRecordsModel>(*backend, m_id);
        m_settings = std::make_unique<ProfileSettingsEditor>(*backend, m_id);
        const QPointer<BrowsingContext> original = backend->context(m_id);
        m_retirement = connect(backend, &AlloyProfileBackend::contextChanged, this,
                               [=, this](const QUuid &id) {
                                   if (id == m_id && backend->context(id) != original) {
                                       m_records->retire();
                                       m_settings->retire();
                                   }
                               });
        m_qml = std::make_unique<QQmlApplicationEngine>();
        m_qml->setInitialProperties({{u"records"_s, QVariant::fromValue(m_records.get())},
                                     {u"settings"_s, QVariant::fromValue(m_settings.get())}});
        m_qml->load(QUrl(u"qrc:/RecordsWindow.qml"_s));
        if (!m_qml->rootObjects().isEmpty()) {
            m_window = qobject_cast<QQuickWindow *>(m_qml->rootObjects().first());
            m_window->show();
        }
    }

    QQuickItem *text(const QString &words) const
    {
        return findText(m_window->contentItem(), words);
    }

    void click(QQuickItem *item)
    {
        QVERIFY(item);
        // Activating the public control follows its real event handler.
        QVERIFY(QMetaObject::invokeMethod(item, "click"));
    }

    bool capture(const QString &name, const QSize &size)
    {
        Browser browser(m_window);
        browser.resize(size);
        QImage previous;
        QImage current;
        if (!waitFor([&] {
                current = m_window->grabWindow();
                const bool equal = !previous.isNull() && previous == current;
                previous = current;
                return equal;
            }))
            return false;
        const QString folder = qEnvironmentVariable("WAKABA_RECORDS_CAPTURES");
        return folder.isEmpty()
                || current.save(folder + u'/' + name + u'-' + QString::number(size.width()) + u'x'
                                + QString::number(size.height()) + u".png"_s);
    }

private slots:
    void init()
    {
        QVERIFY(m_home.isValid());
        // Share the production registry's layout with its profile window.
        ProfileRegistry registry(m_home.path());
        const auto id = registry.prepareNew();
        QVERIFY(id);
        m_id = *id;
        m_folder = registry.folderOf(m_id);
        std::optional<bool> made;
        m_engine.profiles()->create(m_folder, password(), [&](bool ok) { made = ok; });
        QVERIFY(waitFor([&] { return made.has_value(); }));
        QVERIFY(*made);
        QVERIFY(m_engine.profiles()->context(m_id));
        bindPages();
        QVERIFY(m_window);
        QVERIFY(waitFor([&] { return m_settings->available(); }));
    }

    void cleanup()
    {
        m_contextGate.release();
        QVERIFY(lock());
        disconnect(m_retirement);
        m_qml.reset();
        m_window = nullptr;
        m_records.reset();
        m_settings.reset();
    }

    void realCatalogueDetailsAndForget()
    {
        QVERIFY(openPage(u"first"_s));
        QVERIFY(waitFor([&] { return m_records->rowCount() == 1; }));
        QCOMPARE(m_records->index(0).data(SiteRecordsModel::Site), u"127.0.0.1"_s);
        // What the site stored can be there before the visit is noted.
        QVERIFY(waitFor([&] {
            return m_records->index(0).data(SiteRecordsModel::LastVisit).toDateTime().isValid();
        }));
        const auto visit = m_records->index(0).data(SiteRecordsModel::LastVisit).toDateTime();
        QCOMPARE(m_records->index(0).data(SiteRecordsModel::ForgetDate).toDateTime(),
                 visit.addSecs(m_engine.profiles()->memoryTime().count()));
        QObject *page = m_window->property("recordsPage").value<QObject *>();
        QVERIFY(page);
        QVERIFY(QMetaObject::invokeMethod(page, "choose", Q_ARG(QString, u"127.0.0.1"_s)));
        QVERIFY(waitFor([&] {
            return m_records->index(0).data(SiteRecordsModel::CookieCount).toInt() >= 2;
        }));
        QVERIFY(m_records->index(0).data(SiteRecordsModel::StoredSize).toLongLong() > 0);
        QVERIFY(text(u"Wakaba cannot list the pages you visited yet."_s));
        for (const QSize size : {QSize(1440, 900), QSize(900, 600)})
            QVERIFY(capture(u"site-records"_s, size));

        QVERIFY(QMetaObject::invokeMethod(page, "ask", Q_ARG(QString, u"127.0.0.1"_s)));
        click(text(u"Forget 127.0.0.1"_s));
        QCOMPARE(m_records->progress(), 1);
        QCOMPARE(m_records->rowCount(), 1);
        QVERIFY(waitFor([&] { return m_records->rowCount() == 0 && m_records->progress() == 0; }));
        QVERIFY(openPage(u"after-forget"_s));
        QCOMPARE(m_server.said().last(), u"after-forget found [fromserver=1] []"_s);
        QVERIFY(waitFor([&] { return m_records->rowCount() == 1; }));
        m_records->forgetAll();
        QVERIFY(waitFor([&] { return m_records->rowCount() == 0 && m_records->progress() == 0; }));
        QVERIFY(openPage(u"after-all"_s));
        QCOMPARE(m_server.said().last(), u"after-all found [fromserver=1] []"_s);
    }

    void settingsControlsPersistAndRetire()
    {
        m_window->setProperty("showSettings", true);
        QVERIFY(waitFor([&] { return text(u"Source, locking and pop-ups"_s); }));
        click(text(u"Source, locking and pop-ups"_s));
        // The times open in their row, and move what is below.
        const auto openTimes = [&](bool open) {
            const auto shows = [&] { return text(u"8 hours"_s) != nullptr; };
            if (!waitFor([&] { return text(u"Lock after no use"_s); }))
                return false;
            if (shows() != open)
                click(text(u"Lock after no use"_s));
            return waitFor([&] { return shows() == open; });
        };
        QVERIFY(openTimes(true));
        click(text(u"30 minutes"_s));
        QCOMPARE(m_settings->lockMinutes(), 30);
        QVERIFY(openTimes(false));
        // The setting switch contains the event-receiving template button.
        auto *toggle = findControl(m_window->contentItem(),
                                   u"Show a notice when a site tries to open another page."_s);
        QVERIFY(toggle);
        click(toggle);
        QVERIFY(!m_settings->popupNotice());
        QVERIFY(!QQmlProperty(toggle, u"Accessible.checked"_s, qmlContext(toggle)).read().toBool());
        QVERIFY(!m_engine.profiles()->settings(m_id)->popupNotice);
        auto *source = findControl(m_window->contentItem(), u"Show the source beside the page"_s);
        QVERIFY(source);
        QVERIFY(m_settings->showSource());
        click(source);
        QVERIFY(!m_settings->showSource());
        QVERIFY(m_settings->sourceProblem().isEmpty());
        QVERIFY(!text(u"Global settings"_s));
        auto *computer = findControl(
                m_window->contentItem(),
                u"Lock when the computer sleeps, the screen locks or someone switches users."_s);
        QVERIFY(computer);
        QVERIFY(m_settings->lockWithComputer());
        for (const bool on : {false, true, false}) {
            click(computer);
            QCOMPARE(m_settings->lockWithComputer(), on);
            QCOMPARE(m_engine.profiles()->settings(m_id)->autoLock.withComputer, on);
            QCOMPARE(QQmlProperty(computer, u"Accessible.checked"_s, qmlContext(computer))
                             .read()
                             .toBool(),
                     on);
        }
        QVERIFY(openTimes(true));
        click(text(u"Never"_s));
        QCOMPARE(m_settings->lockMinutes(), 0);
        QVERIFY(!m_settings->lockWithComputer());
        QVERIFY(findAccessibleText(m_window->contentItem(),
                                   u"\"Never\" turns off the timer. Other locks still work."_s));
        for (const QSize size : {QSize(1440, 900), QSize(900, 600)})
            QVERIFY(capture(u"profile-settings"_s, size));
        QVERIFY(lock());
        QCOMPARE(m_records->rowCount(), 0);
        QVERIFY(!m_settings->available());
        std::optional<bool> unlocked;
        m_engine.profiles()->unlock(m_folder, password(), [&](bool ok) { unlocked = ok; });
        QVERIFY(waitFor([&] { return unlocked.has_value(); }));
        QVERIFY(*unlocked);
        ProfileSettingsEditor fresh(*m_engine.profiles(), m_id);
        QCOMPARE(fresh.lockMinutes(), 0);
        QVERIFY(!fresh.lockWithComputer());
        QVERIFY(!fresh.popupNotice());
        QVERIFY(!fresh.showSource());
        // The old components never regain their old unlock's rights.
        m_settings->setLockMinutes(1);
        m_settings->setLockWithComputer(true);
        QCOMPARE(toMinutes(m_engine.profiles()->settings(m_id)->autoLock.time), 0);
        QVERIFY(!m_engine.profiles()->settings(m_id)->autoLock.withComputer);
    }

    void refusedNativePolicyRestoresTheSavedChoice()
    {
        CefRefPtr<FakeAlloyProfile> native = new FakeAlloyProfile;
        const auto context = m_engine.profiles()->context(m_id)->native().context;
        AlloyCalls calls;
        calls.open = [native](const QString &) { return CefRefPtr<AlloyProfile>(native); };
        calls.makeContext = [context](CefRefPtr<AlloyProfile>, AlloyCalls::Sites,
                                      AlloyCalls::ContextReady ready) { ready(true, context); };
        QThreadPool workers;
        EncryptedProfile profile(m_folder, calls, ProfileTimes(), workers);
        std::optional<bool> opened;
        int reasonsAtPublication = -1;
        connect(&profile, &EncryptedProfile::contextChanged, this, [&] {
            if (profile.context())
                reasonsAtPublication = native->systemReasons.last();
        });
        profile.unlock(password(), [&](bool ok) { opened = ok; });
        QVERIFY(waitFor([&] { return opened.has_value(); }));
        QVERIFY(*opened);
        QCOMPARE(native->systemReasons,
                 QList<int>({systemLockReasons(AutoLock{}), systemLockReasons(AutoLock{})}));
        QCOMPARE(reasonsAtPublication, systemLockReasons(AutoLock{}));
        auto settings = *profile.settings();
        settings.autoLock.withComputer = false;
        native->refusedSystemReasons = 0;
        QVERIFY(!profile.setSettings(settings));
        QVERIFY(profile.settings()->autoLock.withComputer);
        QCOMPARE(native->systemReasons.last(), systemLockReasons(AutoLock{}));
        native->refusedSystemReasons = -1;
        QVERIFY(profile.setSettings(settings));
        QCOMPARE(native->systemReasons.last(), 0);
        QVERIFY(!profile.settings()->autoLock.withComputer);
        profile.lock([](bool) { });
        native->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QVERIFY(waitFor([&] { return profile.isLocked(); }));
        opened.reset();
        profile.unlock(password(), [&](bool ok) { opened = ok; });
        QVERIFY(waitFor([&] { return opened.has_value(); }));
        QVERIFY(*opened);
        QCOMPARE(native->systemReasons.last(), 0);
        QCOMPARE(reasonsAtPublication, 0);
        profile.lock([](bool) { });
        native->answerLocks(ALLOY_SETTINGS_OK, ALLOY_PROFILE_LOCKED);
        QVERIFY(waitFor([&] { return profile.isLocked(); }));
        workers.waitForDone();
    }

    void nativeSystemLocksRespectTheProfileChoice_data()
    {
        QTest::addColumn<QString>("trigger");
        QTest::addColumn<ProfileSession::LockReason>("reason");
        QTest::newRow("sleep") << u"sleep"_s << ProfileSession::LockReason::Sleep;
        QTest::newRow("screen") << u"logind-lock"_s << ProfileSession::LockReason::ScreenLock;
        QTest::newRow("switch") << u"switch"_s << ProfileSession::LockReason::UserSwitch;
    }

    void systemEventDuringOpeningShowsItsReason_data()
    {
        QTest::addColumn<QString>("trigger");
        QTest::addColumn<ProfileSession::LockReason>("reason");
        QTest::addColumn<QString>("message");
        QTest::addColumn<bool>("storedOn");
        for (const bool on : {false, true}) {
            const QByteArray suffix = on ? "-on" : "-off";
            QTest::newRow(("sleep" + suffix).constData())
                    << u"sleep"_s << ProfileSession::LockReason::Sleep
                    << u"Locked when the computer went to sleep"_s << on;
            QTest::newRow(("screen" + suffix).constData())
                    << u"logind-lock"_s << ProfileSession::LockReason::ScreenLock
                    << u"Locked together with the screen"_s << on;
            QTest::newRow(("switch" + suffix).constData())
                    << u"switch"_s << ProfileSession::LockReason::UserSwitch
                    << u"Locked when someone else used the computer"_s << on;
        }
    }

    void systemEventDuringOpeningShowsItsReason()
    {
        if (!qEnvironmentVariableIsSet("WAKABA_PRIVATE_LOGIND"))
            QSKIP("Run through test_systemlocks.py for an owned private system bus");
        QFETCH(QString, trigger);
        QFETCH(ProfileSession::LockReason, reason);
        QFETCH(QString, message);
        QFETCH(bool, storedOn);
        auto *backend = m_engine.profiles();
        const auto native = m_native;
        m_settings->setLockMinutes(0);
        m_settings->setLockWithComputer(storedOn);
        QCOMPARE(backend->settings(m_id)->autoLock.withComputer, storedOn);
        QVERIFY(lock());
        const QString handle = u"opening-"_s + idToText(m_id).left(8);
        ProfileRegistry registry(m_home.path());
        QCOMPARE(registry.add(m_id, handle), RegistryResult::Done);
        BrowserWindows windows(&m_engine, m_home.path());
        BrowserWindow *opened = windows.open(EntryKind::Profile, m_id);
        QVERIFY(opened);
        QQuickWindow *window = opened->window();
        auto *session = windows.sessions()->session(m_id);
        QVERIFY(session);
        const auto unlock = [&] {
            if (!session->unlock(password()))
                return false;
            windows.holders()->expect(opened->entries()->window(), m_id);
            return true;
        };
        Browser(window).resize({1440, 900});
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        int published = 0;
        QObject observation;
        connect(backend, &AlloyProfileBackend::contextChanged, &observation, [&](const QUuid &id) {
            if (id == m_id && backend->context(id))
                ++published;
        });
        m_contextGate.holdNext();
        QVERIFY(unlock());
        QVERIFY(waitFor([&] { return m_contextGate.waiting(); }, profilePatience));
        QCOMPARE(session->state(), ProfileSession::State::Unlocking);
        QCOMPARE(native->GetState(), ALLOY_PROFILE_UNLOCKED);
        QVERIFY(!backend->context(m_id));
        QVERIFY(triggerSystemLock(trigger));
        QVERIFY(waitFor(
                [&] {
                    return session->state() == ProfileSession::State::Locked
                            && native->GetState() == ALLOY_PROFILE_LOCKED;
                },
                profilePatience));
        QCOMPARE(published, 0);
        QCOMPARE(opened->controller()->lockReason(), int(reason));
        QVERIFY(waitFor([&] { return findText(window->contentItem(), message); }));
        m_contextGate.release();
        QVERIFY(unlock());
        QVERIFY(waitFor([&] { return session->state() == ProfileSession::State::Unlocked; },
                        profilePatience));
        QCOMPARE(published, 1);
        QCOMPARE(backend->settings(m_id)->autoLock.withComputer, storedOn);
        if (storedOn) {
            QVERIFY(triggerSystemLock(trigger));
            QVERIFY(waitFor([&] { return session->state() == ProfileSession::State::Locked; },
                            profilePatience));
            QCOMPARE(native->GetState(), ALLOY_PROFILE_LOCKED);
        } else {
            const QUuid witnessId = QUuid::createUuid();
            std::optional<bool> made;
            backend->create(m_home.filePath(idToText(witnessId)), password(),
                            [&](bool ok) { made = ok; });
            QVERIFY(waitFor([&] { return made.has_value(); }, profilePatience));
            QVERIFY(*made);
            const auto witness = m_native;
            auto policy = *backend->settings(witnessId);
            policy.autoLock.time = AutoLockTime::Never;
            QVERIFY(backend->setSettings(witnessId, policy));
            QVERIFY(triggerSystemLock(trigger));
            QVERIFY(waitFor([&] { return witness->GetState() == ALLOY_PROFILE_LOCKED; },
                            profilePatience));
            QCOMPARE(session->state(), ProfileSession::State::Unlocked);
            QCOMPARE(native->GetState(), ALLOY_PROFILE_UNLOCKED);
            QVERIFY(openPage(u"off-after-interrupted-opening"_s));
            QVERIFY(session->lock(ProfileSession::LockReason::Kid));
            closePages();
            QVERIFY(waitFor([&] { return session->state() == ProfileSession::State::Locked; },
                            profilePatience));
        }
    }

    void nativeSystemLocksRespectTheProfileChoice()
    {
        if (!qEnvironmentVariableIsSet("WAKABA_PRIVATE_LOGIND"))
            QSKIP("Run through test_systemlocks.py for an owned private system bus");
        QFETCH(QString, trigger);
        QFETCH(ProfileSession::LockReason, reason);
        auto *backend = m_engine.profiles();
        const auto ownNative = m_native;
        m_settings->setLockMinutes(0);
        m_settings->setLockWithComputer(false);
        const QUuid witness = QUuid::createUuid();
        const QString witnessFolder = m_home.filePath(idToText(witness));
        std::optional<bool> made;
        backend->create(witnessFolder, password(), [&](bool ok) { made = ok; });
        QVERIFY(waitFor([&] { return made.has_value(); }, profilePatience));
        QVERIFY(*made);
        const auto witnessNative = m_native;
        auto witnessSettings = *backend->settings(witness);
        QVERIFY(witnessSettings.autoLock.withComputer);
        witnessSettings.autoLock.time = AutoLockTime::Never;
        QVERIFY(backend->setSettings(witness, witnessSettings));
        QList<ProfileSession::LockReason> ownReasons;
        QList<ProfileSession::LockReason> witnessReasons;
        QObject observation;
        connect(backend, &AlloyProfileBackend::lockedByItself, &observation,
                [&](const QUuid &id, ProfileSession::LockReason actual) {
                    if (id == m_id)
                        ownReasons << actual;
                    if (id == witness)
                        witnessReasons << actual;
                });
        for (int round = 0; round != 2; ++round) {
            if (round != 0) {
                QVERIFY(lock());
                QVERIFY(unlock(m_folder));
                QVERIFY(unlock(witnessFolder));
            }
            QVERIFY(!backend->settings(m_id)->autoLock.withComputer);
            const auto retained = backend->context(m_id);
            witnessReasons.clear();
            QVERIFY(triggerSystemLock(trigger));
            // The enabled peer's actual acknowledgement is the delivery witness,
            // not a delay or NotifyLockSignal pretending to be an OS event.
            QVERIFY(waitFor(
                    [&] {
                        return witnessReasons.contains(reason)
                                && witnessNative->GetState() == ALLOY_PROFILE_LOCKED;
                    },
                    profilePatience));
            QVERIFY(!backend->context(witness));
            QCOMPARE(backend->context(m_id), retained);
            QCOMPARE(ownNative->GetState(), ALLOY_PROFILE_UNLOCKED);
            QVERIFY(ownReasons.isEmpty());
            QVERIFY(openPage(u"system-ignored-%1"_s.arg(round)));
        }
        ProfileSettingsEditor fresh(*backend, m_id);
        fresh.setLockWithComputer(true);
        QVERIFY(backend->settings(m_id)->autoLock.withComputer);
        QVERIFY(triggerSystemLock(trigger));
        QVERIFY(waitFor(
                [&] {
                    return ownReasons.contains(reason)
                            && ownNative->GetState() == ALLOY_PROFILE_LOCKED;
                },
                profilePatience));
        QVERIFY(!backend->context(m_id));
        closePages();
        ownReasons.clear();
        QVERIFY(unlock(m_folder));
        QVERIFY(backend->settings(m_id)->autoLock.withComputer);
        QVERIFY(triggerSystemLock(trigger));
        QVERIFY(waitFor(
                [&] {
                    return ownReasons.contains(reason)
                            && ownNative->GetState() == ALLOY_PROFILE_LOCKED;
                },
                profilePatience));
        QVERIFY(!backend->context(m_id));
    }

    void refusedSettingsReturnToTheirValueWithAnInlineReason()
    {
        QVERIFY(openPage(u"fenced-settings"_s));
        m_window->setProperty("showSettings", true);
        bool tried = false;
        connect(
                m_page, &PageView::closed, this,
                [&] {
                    // Delete-all's live retirement runs with its settings journal fenced.
                    m_settings->setLockMinutes(30);
                    m_settings->setPopupNotice(false);
                    tried = true;
                },
                Qt::SingleShotConnection);
        std::optional<bool> forgotten;
        m_engine.profiles()->forgetAll(m_id, [&](bool ok) { forgotten = ok; });
        QVERIFY(waitFor([&] { return forgotten.has_value(); }));
        QVERIFY(*forgotten);
        QVERIFY(tried);
        QCOMPARE(m_settings->lockMinutes(), 15);
        QVERIFY(m_settings->popupNotice());
        QVERIFY(!m_settings->lockProblem().isEmpty());
        QVERIFY(!m_settings->popupProblem().isEmpty());
        QVERIFY(waitFor([&] { return text(u"Source, locking and pop-ups"_s); }));
        click(text(u"Source, locking and pop-ups"_s));
        QVERIFY(waitFor([&] { return text(u"This setting could not be saved. Try again."_s); }));
        for (const QSize size : {QSize(1440, 900), QSize(900, 600)})
            QVERIFY(capture(u"settings-save-refused"_s, size));
        // A later choice can be saved normally; the earlier one is never replayed.
        m_settings->setLockMinutes(30);
        m_settings->setPopupNotice(false);
        QCOMPARE(m_settings->lockMinutes(), 30);
        QVERIFY(!m_settings->popupNotice());
        QVERIFY(m_settings->lockProblem().isEmpty());
        QVERIFY(m_settings->popupProblem().isEmpty());
    }

    void overlappingForgetKeepsItsRowPending()
    {
        QVERIFY(openPage(u"overlap"_s));
        QVERIFY(waitFor([&] { return m_records->rowCount() == 1; }));
        std::optional<bool> first;
        m_engine.profiles()->forgetAll(m_id, [&](bool ok) { first = ok; });
        m_records->forget(u"127.0.0.1"_s);
        QCOMPARE(m_records->progress(), 1);
        QCOMPARE(m_records->forgettingSites(), QStringList({u"127.0.0.1"_s}));
        QCOMPARE(m_records->rowCount(), 1);
        QVERIFY(waitFor([&] {
            return first.has_value() && m_records->progress() == 0 && m_records->rowCount() == 0;
        }));
        QVERIFY(*first);
    }

    void idleChoiceTakesEffectInTheEngine()
    {
        m_settings->setLockWithComputer(false);
        m_settings->setLockMinutes(1);
        QCOMPARE(m_settings->lockMinutes(), 1);
        QVERIFY(!m_settings->lockWithComputer());
        QVERIFY(waitFor([&] { return !m_engine.profiles()->context(m_id); }, 90000));
        QVERIFY(!m_settings->available());
        QCOMPARE(m_records->rowCount(), 0);
    }

    void decayUpdatesOpenPage()
    {
        QVERIFY(openPage(u"decay"_s));
        QVERIFY(waitFor([&] { return m_records->rowCount() == 1; }));
        std::optional<bool> changed;
        QThreadPool::globalInstance()->start([&, native = m_native] {
            const bool ok = native->SetDecaySettings(6, ALLOY_DECAY_SINCE_LAST_VISIT);
            QMetaObject::invokeMethod(this, [&, ok] { changed = ok; });
        });
        QVERIFY(waitFor([&] { return changed.has_value(); }));
        QVERIFY(*changed);
        QVERIFY(waitFor([&] { return m_records->rowCount() == 0; }, 45000));
        QVERIFY(m_page->isEmpty());
    }
};

int main(int argc, char **argv)
{
    if (const auto exitCode = Engine::runHelperProcess(argc, argv))
        return *exitCode;
    platform::prepareProcess();
    QGuiApplication app(argc, argv);
    QGuiApplication::setQuitOnLastWindowClosed(false);
    CefRefPtr<AlloyProfile> native;
    ContextGate contextGate;
    AlloyCalls calls = AlloyCalls::real();
    calls.makeContext = [&, make = calls.makeContext](CefRefPtr<AlloyProfile> profile,
                                                      AlloyCalls::Sites sites,
                                                      AlloyCalls::ContextReady ready) {
        contextGate.submit([&, profile, sites, ready, make] {
            make(profile, sites,
                 [&, profile, ready](bool ok, CefRefPtr<CefRequestContext> context) {
                     if (ok)
                         native = profile;
                     ready(ok, context);
                 });
        });
    };
    Engine engine(std::make_unique<AlloyProfileBackend>(calls, ProfileTimes()));
    if (!engine.start(argc, argv))
        return 1;
    TestRecordsPages test(engine, native, contextGate);
    const int result = QTest::qExec(&test, argc, argv);
    native = nullptr;
    return result;
}

#include "tst_recordspages.moc"
