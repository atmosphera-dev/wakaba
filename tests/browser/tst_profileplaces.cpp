// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profilewindowfortests.h"

#include "alloyprofilebackend.h"
#include "browserwindows.h"
#include "contexts_p.h"
#include "profilewindows.h"
#include "profilesettingseditor.h"
#include "siterecordsmodel.h"
#include "windowtabs.h"

#include <QDir>
#include <QImage>
#include <QQmlProperty>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTemporaryDir>

#include <algorithm>
#include <utility>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

constexpr int profilePatience = 60000;
const QString noticeSetting = u"Show a notice when a site tries to open another page."_s;
const QString popupMessage = u"This site tried to open another page"_s;

// Observe the exact native activity callback without replacing its real effect.
class ActivityObservation
{
public:
    explicit ActivityObservation(BrowsingContext *context) : m_context(context)
    {
        auto &native = const_cast<BrowsingContext::Native &>(context->native());
        m_original = std::move(native.activity);
        native.activity = [this] {
            ++count;
            if (m_original)
                m_original();
        };
    }
    ~ActivityObservation()
    {
        if (m_context)
            const_cast<BrowsingContext::Native &>(m_context->native()).activity =
                    std::move(m_original);
    }

    int count = 0;

private:
    QPointer<BrowsingContext> m_context;
    std::function<void()> m_original;
};

} // namespace

class TestProfilePlaces : public QObject
{
    Q_OBJECT

public:
    explicit TestProfilePlaces(Engine &engine) : m_engine(engine) { }

private:
    ProfileWindows *profiles() const { return m_windows->profiles(); }
    ProfilesController *controller() const { return profiles()->controller(); }
    PageView *view() const { return m_window->property("view").value<PageView *>(); }
    QObject *owner() const { return m_window->property("currentOwner").value<QObject *>(); }
    SiteRecordsModel *records() const
    {
        return owner() ? owner()->property("records").value<SiteRecordsModel *>() : nullptr;
    }
    ProfileSettingsEditor *settings() const
    {
        return owner() ? owner()->property("settings").value<ProfileSettingsEditor *>() : nullptr;
    }
    QQuickItem *control(const QString &name) const
    {
        return findItem(m_window->contentItem(), [&](QQuickItem *item) {
            return item->inherits("QQuickAbstractButton")
                    && QQmlProperty(item, u"Accessible.name"_s, qmlContext(item)).read() == name;
        });
    }
    bool click(const QString &name)
    {
        QQuickItem *item = nullptr;
        if (!waitFor([&] { return (item = control(name)); }))
            return false;
        Window(m_window).click(item);
        return true;
    }
    QQuickItem *recordsPage() const
    {
        return findItem(m_window->contentItem(), [](QQuickItem *item) {
            return item->property("historyUnavailable").isValid();
        });
    }
    // Whether the settings or the site records are shown.
    bool isPlaceShown() const
    {
        return findItem(m_window->contentItem(), [&](QQuickItem *item) {
            return item->inherits("QQuickAbstractButton")
                    && QQmlProperty(item, u"Accessible.name"_s, qmlContext(item))
                               .read()
                               .toString()
                               .startsWith(u"Back to ");
        });
    }
    // Null while it isn't shown.
    QQuickItem *addressField() const
    {
        return findItem(m_window->contentItem(),
                        [](QQuickItem *item) { return item->property("edited").isValid(); });
    }
    QQuickItem *confirmation(const QString &text) const
    {
        QQuickItem *question = findItem(m_window->contentItem(), [&](QQuickItem *item) {
            return item->property("forgetText") == text;
        });
        if (!question)
            return nullptr;
        return findItem(question, [&](QQuickItem *item) {
            return item->inherits("QQuickAbstractButton") && item->property("text") == text;
        });
    }
    bool backToBrowsing()
    {
        QQuickItem *back = findItem(m_window->contentItem(), [&](QQuickItem *item) {
            return item->inherits("QQuickAbstractButton")
                    && QQmlProperty(item, u"Accessible.name"_s, qmlContext(item))
                               .read()
                               .toString()
                               .startsWith(u"Back to ");
        });
        if (!back)
            return false;
        Window(m_window).click(back);
        return waitFor([&] {
            return !recordsPage() && !findItem(m_window->contentItem(), [](QQuickItem *item) {
                return item->property("showComputerLock").isValid();
            });
        });
    }
    bool create(const QString &handle)
    {
        if (!profiles()->hasProfiles()) {
            if (!beginProfile(m_window, handle, u"places-test"_s))
                return false;
        } else {
            if (!click(u"Add profile"_s)
                || !waitFor([&] { return passwordInputs(m_window).size() == 2; }))
                return false;
            QQuickItem *field = Window(m_window).itemWith("label", u"Handle"_s);
            if (!field)
                return false;
            typeInto(field, handle);
            const auto inputs = passwordInputs(m_window);
            typeInto(inputs.first(), u"places-test"_s);
            typeInto(inputs.last(), u"places-test"_s);
            QTest::keyClick(m_window, Qt::Key_Return);
        }
        return waitFor(
                [&] {
                    return controller()->handle() == handle && !controller()->isLocked()
                            && records() && settings() && settings()->available();
                },
                profilePatience);
    }
    bool openCookies(const QString &tag)
    {
        if (!view())
            return false;
        view()->open(m_server.address(u"cookies.html?"_s + tag));
        return waitFor(
                [&] {
                    const auto messages = m_server.said();
                    return std::any_of(messages.cbegin(), messages.cend(),
                                       [&](const QString &said) {
                                           return said.startsWith(tag + u" found ["_s);
                                       });
                },
                profilePatience);
    }
    QString said(const QString &tag) const
    {
        const auto messages = m_server.said();
        const auto found = std::find_if(messages.begin(), messages.end(), [&](const QString &line) {
            return line.startsWith(tag + u" found ["_s);
        });
        return found == messages.end() ? QString() : *found;
    }
    bool recordCount(int count)
    {
        QPointer<SiteRecordsModel> original = records();
        if (!original)
            return false;
        const bool finished = waitFor(
                [&] {
                    return !original || controller()->isLocked() || original->rowCount() == count;
                },
                profilePatience);
        const bool retained = original && !controller()->isLocked() && records() == original;
        if (!finished || !retained)
            qWarning() << "Record outcome lost its original owner; locked"
                       << controller()->isLocked() << "reason" << controller()->lockReason();
        return finished && retained && original->rowCount() == count;
    }
    bool chooseSite()
    {
        QPointer<SiteRecordsModel> original = records();
        return click(u"127.0.0.1"_s)
                && waitFor(
                        [&] {
                            return !original || controller()->isLocked()
                                    || original->index(0)
                                               .data(SiteRecordsModel::CookieCount)
                                               .toInt()
                                    >= 2;
                        },
                        profilePatience)
                && original && !controller()->isLocked() && records() == original
                && original->rowCount() == 1;
    }
    bool capture(const QString &name)
    {
        const QString output = qEnvironmentVariable("WAKABA_PROFILE_PLACES_CAPTURE");
        if (output.isEmpty())
            return true;
        if (!QDir().mkpath(output))
            return false;
        for (const QSize size : {QSize(1440, 900), QSize(900, 600)}) {
            Browser(m_window).resize(size);
            QImage previous;
            QImage final;
            if (!waitFor([&] {
                    const QImage now = m_window->grabWindow();
                    const bool stable = !previous.isNull() && previous == now && now.size() == size;
                    previous = now;
                    if (stable)
                        final = now;
                    return stable;
                })
                || !final.save(QDir(output).filePath(
                        u"%1-%2x%3.png"_s.arg(name).arg(size.width()).arg(size.height()))))
                return false;
        }
        Browser(m_window).resize({1440, 900});
        return true;
    }

private slots:
    void init()
    {
        QTest::failOnWarning(QRegularExpression(u".*TypeError.*"_s));
        QTest::failOnWarning(QRegularExpression(u".*No such.*"_s));
        m_directory = std::make_unique<QTemporaryDir>();
        QVERIFY(m_directory->isValid());
        m_windows = std::make_unique<BrowserWindows>(&m_engine, m_directory->path());
        m_window = m_windows->openProfiles();
        QVERIFY(m_window);
        QVERIFY(QTest::qWaitForWindowExposed(m_window));
        m_window->requestActivate();
        QTRY_VERIFY(m_window->isActive());
        QVERIFY(create(u"Volcano"_s));
    }
    void cleanup()
    {
        profiles()->sessions()->lockAll(ProfileSession::LockReason::Sleep);
        QVERIFY(waitFor([&] { return profiles()->sessions()->allLocked(); }, profilePatience));
        m_windows.reset();
        m_directory.reset();
        QTRY_VERIFY_WITH_TIMEOUT(pageProcesses().size() <= 1, patience);
        m_server.clear();
    }

    void nativeRecordsDetailsAndOneAllForget()
    {
        QVERIFY(control(u"Site records"_s));
        QVERIFY(control(u"Settings"_s));
        QVERIFY(openCookies(u"first"_s));
        QVERIFY(click(u"Site records"_s));
        QTRY_VERIFY(recordsPage());
        QVERIFY(recordCount(1));
        QVERIFY(chooseSite());
        QVERIFY(records()->index(0).data(SiteRecordsModel::StoredSize).toLongLong() > 0);
        QVERIFY(Window(m_window).itemWith("text",
                                          u"Wakaba cannot list the pages you visited yet."_s));
        QVERIFY(capture(u"records-details"_s));
        QVERIFY(click(u"Forget 127.0.0.1"_s));
        QTRY_VERIFY(confirmation(u"Forget 127.0.0.1"_s));
        QVERIFY(capture(u"forget-site"_s));
        Window(m_window).click(confirmation(u"Forget 127.0.0.1"_s));
        QVERIFY(recordCount(0));
        QTRY_VERIFY(records() && records()->progress() == 0);
        QVERIFY(backToBrowsing());
        QVERIFY(openCookies(u"after-one"_s));
        QCOMPARE(said(u"after-one"_s), u"after-one found [fromserver=1] []"_s);
        QVERIFY(click(u"Site records"_s));
        QVERIFY(recordCount(1));
        QVERIFY(click(u"Forget all sites"_s));
        QTRY_VERIFY(confirmation(u"Forget all sites"_s));
        QVERIFY(capture(u"forget-all"_s));
        Window(m_window).click(confirmation(u"Forget all sites"_s));
        QVERIFY(recordCount(0));
        QTRY_VERIFY(records() && records()->progress() == 0);
        QVERIFY(backToBrowsing());
        QVERIFY(openCookies(u"after-all"_s));
        QCOMPARE(said(u"after-all"_s), u"after-all found [fromserver=1] []"_s);
    }

    void sameDomainQuestionDoesNotCrossProfiles()
    {
        QVERIFY(openCookies(u"first-profile"_s));
        const QUuid first = controller()->selected();
        QPointer<SiteRecordsModel> firstRecords = records();
        QPointer<ProfileSettingsEditor> firstSettings = settings();
        QVERIFY(click(u"Site records"_s));
        QVERIFY(recordCount(1));
        QVERIFY(chooseSite());
        QVERIFY(click(u"Forget 127.0.0.1"_s));
        QTRY_VERIFY(recordsPage() && recordsPage()->property("question").toInt() != 0);
        QVERIFY(create(u"School"_s));
        const QUuid second = controller()->selected();
        QVERIFY(second != first);
        QVERIFY(records() != firstRecords);
        QVERIFY(settings() != firstSettings);
        QVERIFY(openCookies(u"second-profile"_s));
        QVERIFY(click(u"Site records"_s));
        QVERIFY(recordCount(1));
        QTRY_VERIFY(recordsPage());
        QCOMPARE(recordsPage()->property("question").toInt(), 0);
        QCOMPARE(recordsPage()->property("chosenSite").toString(), QString());
        QVERIFY(firstRecords && firstSettings);
        QVERIFY(!firstRecords->active());
        QVERIFY(click(u"Volcano"_s));
        QTRY_COMPARE(records(), firstRecords.data());
        QCOMPARE(settings(), firstSettings.data());
        QVERIFY(!recordsPage());
        QVERIFY(click(u"Site records"_s));
        QTRY_VERIFY(recordsPage());
        QCOMPARE(recordsPage()->property("question").toInt(), 0);
        QVERIFY(chooseSite());
        QPointer<SiteRecordsModel> old = records();
        const QString generation = owner()->property("generation").toString();
        QVERIFY(click(u"School"_s));
        QVERIFY(profiles()->sessions()->session(first)->lock(ProfileSession::LockReason::Sleep));
        QVERIFY(old);
        QCOMPARE(old->rowCount(), 0);
        QVERIFY(!old->active());
        QVERIFY(!firstSettings->available());
        QVERIFY(waitFor(
                [&] {
                    return profiles()->sessions()->session(first)->state()
                            == ProfileSession::State::Locked;
                },
                profilePatience));
        QVERIFY(click(u"Volcano"_s));
        QVERIFY(!control(u"Site records"_s));
        QVERIFY(!control(u"Settings"_s));
        QVERIFY(submitUnlock(m_window, u"places-test"_s));
        QVERIFY(waitFor([&] { return records() && settings() && settings()->available(); },
                        profilePatience));
        QVERIFY(owner()->property("generation").toString() != generation);
        QTRY_VERIFY(!old && !firstSettings);
        QVERIFY(click(u"Site records"_s));
        QTRY_VERIFY(recordsPage());
        QCOMPARE(recordsPage()->property("question").toInt(), 0);
    }

    void settingsReachBrowsingAndTheLaterLockReason()
    {
        const QUuid first = controller()->selected();
        QVERIFY(create(u"School"_s));
        const QUuid second = controller()->selected();
        controller()->select(u"Volcano"_s);
        QTRY_VERIFY(settings() && settings()->available());
        ActivityObservation firstActivity(m_engine.profiles()->context(first));
        ActivityObservation secondActivity(m_engine.profiles()->context(second));
        QVERIFY(click(u"Settings"_s));
        QVERIFY(click(u"30 minutes"_s));
        QTRY_VERIFY(settings() && settings()->lockMinutes() == 30);
        QVERIFY(click(noticeSetting));
        QTRY_VERIFY(settings() && !settings()->popupNotice());
        QVERIFY(firstActivity.count > 0);
        QCOMPARE(secondActivity.count, 0);
        QVERIFY(!control(u"Global settings"_s));
        QVERIFY(!control(
                u"Lock when the computer sleeps, the screen locks or someone switches users."_s));
        QVERIFY(capture(u"settings"_s));
        const int firstBefore = firstActivity.count;
        controller()->select(u"School"_s);
        QTRY_VERIFY(settings() && settings()->available());
        QVERIFY(settings()->popupNotice());
        QCOMPARE(settings()->lockMinutes(), 15);
        QVERIFY(click(u"Settings"_s));
        QVERIFY(click(u"1 hour"_s));
        QTRY_VERIFY(settings() && settings()->lockMinutes() == 60);
        QCOMPARE(firstActivity.count, firstBefore);
        QVERIFY(secondActivity.count > 0);
        controller()->select(u"Volcano"_s);
        QTRY_VERIFY(view());
        view()->open(m_server.address(u"popups.html?loop"_s));
        auto *tabs = m_window->property("tabs").value<WindowTabs *>();
        QVERIFY(tabs);
        QVERIFY(waitFor([&] { return tabs->isPopupBlocked(); }, profilePatience));
        QVERIFY(!Window(m_window).itemWith("text", popupMessage));
        QVERIFY(click(u"Settings"_s));
        QVERIFY(click(noticeSetting));
        QTRY_VERIFY(settings() && settings()->popupNotice());
        QVERIFY(backToBrowsing());
        QTRY_VERIFY(Window(m_window).itemWith("text", popupMessage));
        // The short idle choice is applied only for this reason/cache check,
        // not as a deadline for the preceding native-window operations.
        QVERIFY(click(u"Settings"_s));
        QVERIFY(click(u"1 minute"_s));
        QTRY_VERIFY(settings() && settings()->lockMinutes() == 1);
        QVERIFY(profiles()->sessions()->session(first)->lock(ProfileSession::LockReason::Idle));
        QVERIFY(waitFor(
                [&] {
                    return profiles()->sessions()->session(first)->state()
                            == ProfileSession::State::Locked;
                },
                profilePatience));
        QTRY_VERIFY(Window(m_window).itemWith("text", u"Locked after 1 minute without use"_s));
        QVERIFY(submitUnlock(m_window, u"places-test"_s));
        QVERIFY(waitFor([&] { return settings() && settings()->available(); }, profilePatience));
        QCOMPARE(settings()->lockMinutes(), 1);
        QVERIFY(settings()->popupNotice());
    }

    // The settings and the records lie over the pages. What acts on those goes back first.
    void keysGoBackToThePages()
    {
        auto *tabs = m_window->property("tabs").value<WindowTabs *>();
        QVERIFY(tabs);
        const int other = tabs->activeTab();
        tabs->add();
        const int tab = tabs->activeTab();
        QVERIFY(other != tab);
        // Something to go back to, and something to go forward to.
        for (const char *tag : {"one", "two", "three"})
            QVERIFY(openCookies(QString::fromLatin1(tag)));
        const auto isAt = [&](const QString &tag) {
            return QUrl(view()->shownAddress()).query() == tag && !view()->isLoading();
        };
        QTRY_VERIFY_WITH_TIMEOUT(isAt(u"three"_s), patience);
        view()->goBack();
        QTRY_VERIFY_WITH_TIMEOUT(isAt(u"two"_s), patience);

        const auto press = [&](const char *keys, const QString &place = u"Settings"_s) {
            tabs->choose(tab);
            if (!click(place) || !waitFor([&] { return isPlaceShown() && !addressField(); }))
                return false;
            QTest::keySequence(m_window, QKeySequence(QString::fromLatin1(keys)));
            return waitFor([&] { return !isPlaceShown() && addressField(); });
        };
        for (const char *place : {"Settings", "Site records"}) {
            QVERIFY2(press("Ctrl+L", QString::fromLatin1(place)), place);
            QTRY_VERIFY2(addressField()->hasActiveFocus(), place);
            QTest::keyClick(m_window, 'x');
            QCOMPARE(addressField()->property("text").toString(), u"x"_s);
            QTest::keyClick(m_window, Qt::Key_Escape);
        }
        for (const char *keys : {"F5", "Ctrl+R"}) {
            QSignalSpy arrived(view(), &PageView::arrived);
            QVERIFY2(press(keys), keys);
            QTRY_VERIFY2_WITH_TIMEOUT(!arrived.isEmpty() && isAt(u"two"_s), keys, patience);
            QTRY_VERIFY2(view()->hasActiveFocus(), keys);
        }
        QVERIFY(press("Alt+Left"));
        QTRY_VERIFY_WITH_TIMEOUT(isAt(u"one"_s), patience);
        QVERIFY(press("Alt+Right"));
        QTRY_VERIFY_WITH_TIMEOUT(isAt(u"two"_s), patience);
        for (const char *keys : {"Ctrl+Tab", "Ctrl+Shift+Tab"}) {
            QVERIFY2(press(keys), keys);
            QCOMPARE(tabs->activeTab(), other);
        }
        QVERIFY(press("Ctrl+T"));
        QCOMPARE(tabs->rowCount(), 3);
        QTRY_VERIFY(addressField()->hasActiveFocus());
        QVERIFY(press("Ctrl+W"));
        QTRY_COMPARE_WITH_TIMEOUT(tabs->rowCount(), 2, patience);
        QVERIFY(tabs->activeTab() != tab);
    }

    // The same with the mouse, where the tabs can be reached.
    void tabsGoBackToThePages()
    {
        auto *tabs = m_window->property("tabs").value<WindowTabs *>();
        QVERIFY(tabs);
        QVERIFY(click(u"Settings"_s));
        QTRY_VERIFY(isPlaceShown());
        QVERIFY(click(u"Add tab"_s));
        QTRY_VERIFY(!isPlaceShown());
        QCOMPARE(tabs->rowCount(), 2);
        QTRY_VERIFY(addressField() && addressField()->hasActiveFocus());
    }

    void questionComesBeforeTheAddress()
    {
        QVERIFY(openCookies(u"asks"_s));
        QTRY_VERIFY_WITH_TIMEOUT(!view()->isLoading(), patience);
        QVERIFY(click(u"Settings"_s));
        QTRY_VERIFY(isPlaceShown());
        run(view(), u"alert('Look here!')"_s);
        QTRY_COMPARE_WITH_TIMEOUT(view()->dialogs()->kind(), PageDialogs::Kind::Alert, patience);
        QTest::keySequence(m_window, QKeySequence(u"Ctrl+L"_s));
        QTRY_VERIFY(!isPlaceShown());
        QTRY_VERIFY(m_window->activeFocusItem()
                    && m_window->activeFocusItem()->property("text") == u"OK"_s);
        QVERIFY(!addressField()->hasActiveFocus());
        QVERIFY(Window(m_window).press(u"OK"_s));
        QTRY_COMPARE(view()->dialogs()->kind(), PageDialogs::Kind::None);
    }

    // Escape stops a page that is loading, but not one that nobody sees.
    void escapeDoesNotStopThePageBehind()
    {
        QTcpServer silent;
        QVERIFY(silent.listen(QHostAddress::LocalHost));
        QVERIFY(openCookies(u"before"_s));
        view()->open(QUrl(u"http://127.0.0.1:%1/"_s.arg(silent.serverPort())));
        QTRY_VERIFY_WITH_TIMEOUT(silent.hasPendingConnections(), patience);
        QVERIFY(click(u"Settings"_s));
        QTRY_VERIFY(isPlaceShown());
        control(u"30 minutes"_s)->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTest::qWait(300);
        QVERIFY(view()->isLoading());
        QVERIFY(backToBrowsing());
        m_window->property("currentOwner").value<QQuickItem *>()->forceActiveFocus();
        QTest::keyClick(m_window, Qt::Key_Escape);
        QTRY_VERIFY(!view()->isLoading());
    }

    // A form for a new profile takes the whole window. It isn't left, and no page changes.
    void keysDoNothingBehindANewProfile()
    {
        auto *tabs = m_window->property("tabs").value<WindowTabs *>();
        QVERIFY(tabs);
        QVERIFY(click(u"Add profile"_s));
        QTRY_COMPARE(passwordInputs(m_window).size(), 2);
        const QQuickItem *keyboard = m_window->activeFocusItem();
        for (const char *keys : {"Ctrl+T", "Ctrl+W", "Ctrl+L"}) {
            const int before = tabs->activeTab();
            QTest::keySequence(m_window, QKeySequence(QString::fromLatin1(keys)));
            QTest::qWait(100);
            QCOMPARE(tabs->rowCount(), 1);
            QCOMPARE(tabs->activeTab(), before);
            QCOMPARE(m_window->activeFocusItem(), keyboard);
        }
        QCOMPARE(passwordInputs(m_window).size(), 2);
    }

    void acceptedForgetFinishesAcrossWindowClose()
    {
        QVERIFY(openCookies(u"before-close"_s));
        const QUuid id = controller()->selected();
        QVERIFY(click(u"Site records"_s));
        QVERIFY(recordCount(1));
        QVERIFY(chooseSite());
        QVERIFY(click(u"Forget 127.0.0.1"_s));
        QTRY_VERIFY(confirmation(u"Forget 127.0.0.1"_s));
        Window(m_window).click(confirmation(u"Forget 127.0.0.1"_s));
        QCOMPARE(records()->progress(), 1);
        QVERIFY(!m_window->close());
        QVERIFY(waitFor(
                [&] {
                    return profiles()->sessions()->allLocked()
                            && (!m_window || !m_window->isVisible());
                },
                profilePatience));
        QVERIFY(!m_engine.profiles()->context(id));
        m_window = m_windows->openProfiles();
        QVERIFY(m_window);
        QVERIFY(QTest::qWaitForWindowExposed(m_window));
        QVERIFY(submitUnlock(m_window, u"places-test"_s));
        QVERIFY(waitFor([&] { return records() && settings() && settings()->available(); },
                        profilePatience));
        QVERIFY(openCookies(u"after-close"_s));
        QCOMPARE(said(u"after-close"_s), u"after-close found [fromserver=1] []"_s);
    }

private:
    Engine &m_engine;
    PageServer m_server;
    std::unique_ptr<QTemporaryDir> m_directory;
    std::unique_ptr<BrowserWindows> m_windows;
    QPointer<QQuickWindow> m_window;
};

WAKABA_BROWSER_TEST_MAIN(TestProfilePlaces)
#include "tst_profileplaces.moc"
