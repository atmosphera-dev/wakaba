// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "windowfortests.h"

#include "alloyprofilebackend.h"
#include "contexts_p.h"
#include "fileserver.h"
#include "listswatcher.h"
#include "openwindows.h"
#include "profilebrowsers.h"
#include "profilescontroller.h"
#include "profilesessions.h"
#include "stylemodel.h"
#include "windowtabs.h"

#include <QAbstractItemModelTester>
#include <QAccessible>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlExpression>
#include <QQmlListReference>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSet>
#include <QTemporaryDir>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

Password testPassword()
{
    QString text = u"profile switching test password"_s;
    return Password::take(text);
}

int profilePagePatience(QSet<QUuid> &waited, const QUuid &profile)
{
    const bool first = !waited.contains(profile);
    waited.insert(profile);
    // Alloy 0.3.1 store writes can hold up a fresh password profile's first page
    // (fixed in 0.3.3). Allow the same navigation the one-minute follow-up used by
    // rare-stalls; never retry or reload it. Later pages retain the normal wait.
    return first ? patience + 60'000 : patience;
}

DownloadList::Id addPendingDownload(DownloadList *list, const std::shared_ptr<int> &cancelled)
{
    const auto id = list->add(
            {u"unfinished.bin"_s, -1,
             [](const QString &folder, const QString &name) -> std::variant<QString, SaveProblem> {
                 return QDir(folder).filePath(name);
             },
             [cancelled] { ++*cancelled; }});
    list->save(id, u"unfinished.bin"_s, 0);
    return id;
}

QQuickItem *downloadStrip(QQuickItem *strips)
{
    return findItem(strips, [](QQuickItem *item) {
        return item->metaObject()->indexOfSignal("otherFolderRequested()") >= 0;
    });
}

QStringList accessibleText(QAccessibleInterface *item)
{
    if (!item)
        return {};
    QStringList result;
    for (const auto kind : {QAccessible::Name, QAccessible::Value, QAccessible::Description})
        result << item->text(kind);
    for (int row = 0; row < item->childCount(); ++row)
        result << accessibleText(item->child(row));
    return result;
}

class Profiles
{
public:
    Profiles(Engine &engine, PageServer &pages)
        : server(pages),
          backend(*engine.profiles()),
          registry(directory.path()),
          sessions(registry, backend),
          controller(sessions, backend),
          browsers(sessions, backend, controller),
          modelTester(&browsers, QAbstractItemModelTester::FailureReportingMode::QtTest)
    {
        QObject::connect(&backend, &AlloyProfileBackend::lockedByItself, &sessions,
                         &ProfileSessions::backendLocked);
    }

    bool create()
    {
        for (const QString &handle : {u"Volcano"_s, u"Ocean"_s}) {
            QSignalSpy created(&sessions, &ProfileSessions::createFinished);
            if (sessions.create(handle, {}, testPassword())
                        != ProfileSessions::CreateResult::Created
                || !QTest::qWaitFor([&] { return created.size() == 1; }, patience)
                || created.first().first().value<ProfileSessions::CreateResult>()
                        != ProfileSessions::CreateResult::Created) {
                return false;
            }
        }
        return browsers.rowCount() == 2;
    }

    bool show()
    {
        QQmlComponent component(&qml, "Wakaba", "ProfileBrowserWindow");
        QObject *object = component.createWithInitialProperties({
                {u"controller"_s, QVariant::fromValue(&controller)},
                {u"browsing"_s, QVariant::fromValue(&browsers)},
                {u"visible"_s, false},
        });
        window = qobject_cast<QQuickWindow *>(object);
        if (!window) {
            qWarning("%s", qPrintable(component.errorString()));
            delete object;
            return false;
        }
        Browser(window).resize({1440, 900});
        window->show();
        return QTest::qWaitForWindowExposed(window)
                && QTest::qWaitFor([&] { return owner() && view(); }, patience);
    }

    bool finish()
    {
        delete window.data();
        sessions.lockAll(ProfileSession::LockReason::Closing);
        return QTest::qWaitFor([&] { return sessions.allLocked(); }, 2 * patience);
    }

    QObject *owner() const
    {
        return window ? window->property("currentOwner").value<QObject *>() : nullptr;
    }
    PageView *view() const { return window->property("view").value<PageView *>(); }
    WindowTabs *tabs() const { return window->property("tabs").value<WindowTabs *>(); }
    DownloadList *downloads() const
    {
        return window->property("downloads").value<DownloadList *>();
    }
    bool select(const QString &handle)
    {
        controller.select(handle);
        return QTest::qWaitFor([&] {
            return browsers.selectedRow() >= 0 && owner()
                    && QUuid(owner()->property("profileId").toString()) == controller.selected();
        });
    }
    bool open(const QUrl &address)
    {
        return QMetaObject::invokeMethod(owner(), "open", Q_ARG(QUrl, address),
                                         Q_ARG(QUrl, QUrl()));
    }
    bool shows(const QString &title)
    {
        const bool ready = QTest::qWaitFor(
                [&] {
                    const Window shown(window);
                    return view() && view()->title() == title && !view()->isLoading()
                            && shown.source() && shown.source()->rowCount() > 0;
                },
                profilePagePatience(pagesWaited, controller.selected()));
        if (!ready) {
            const Window shown(window);
            const PageView *page = view();
            qWarning() << "Profile page wait" << title << "owner shown"
                       << (owner() && owner()->property("shown").toBool()) << "locked"
                       << controller.isLocked() << "window visible" << window->isVisible()
                       << "server requests" << server.requests();
            if (page) {
                qWarning() << "Page" << page->title() << page->shownAddress() << "wanted"
                           << page->address() << "loading" << page->isLoading() << "own"
                           << page->isOwnPage() << "stopped" << page->isStopped() << "visible"
                           << page->isVisible() << "awake" << page->isAwake() << "size"
                           << page->size() << "source rows"
                           << (shown.source() ? shown.source()->rowCount() : -1);
                const auto *context = page->context();
                qWarning() << "Context" << context << "ready" << (context && context->isReady());
                if (context && context->isReady()) {
                    const auto state = AlloyGetDataReadiness(context->native().context);
                    qWarning() << "Filter state" << (state ? int(listsState(*state)) : -1);
                }
            }
        }
        return ready;
    }
    QQuickItem *field() const
    {
        return findItem(window->contentItem(),
                        [](QQuickItem *item) { return item->inherits("QQuickTextField"); });
    }
    void draft(const QString &text) const
    {
        QTest::keyClick(window, Qt::Key_L, Qt::ControlModifier);
        for (const QChar letter : text)
            QTest::keyClick(window, letter.toLatin1());
    }
    QString draft() const { return field()->property("text").toString(); }

    QTemporaryDir directory;
    PageServer &server;
    AlloyProfileBackend &backend;
    ProfileRegistry registry;
    ProfileSessions sessions;
    ProfilesController controller;
    ProfileBrowsers browsers;
    QAbstractItemModelTester modelTester;
    QQmlEngine qml;
    QPointer<QQuickWindow> window;
    QSet<QUuid> pagesWaited;
};

bool capture(QQuickWindow *window, const QString &directory, const QSize &size,
             const QString &prefix = u"two-unlocked"_s)
{
    Browser(window).resize(size);
    QImage previous;
    QImage final;
    const bool settled = QTest::qWaitFor(
            [&] {
                const QImage now = window->grabWindow();
                const bool same = !previous.isNull() && previous == now && now.size() == size;
                previous = now;
                if (same)
                    final = now;
                return same;
            },
            patience);
    return settled
            && final.save(QDir(directory).filePath(
                    u"%1-%2x%3.png"_s.arg(prefix).arg(size.width()).arg(size.height())));
}

} // namespace

class TestProfileTabs : public QObject
{
    Q_OBJECT

public:
    explicit TestProfileTabs(Engine &engine) : m_engine(engine) { }

private slots:
    void freshProfilePageWaitIsUsedOncePerProfile()
    {
        QSet<QUuid> waited;
        const QUuid first = QUuid::createUuid();
        const QUuid second = QUuid::createUuid();
        QCOMPARE(profilePagePatience(waited, first), 75'000);
        QCOMPARE(profilePagePatience(waited, first), patience);
        QCOMPARE(profilePagePatience(waited, second), 75'000);
        QCOMPARE(profilePagePatience(waited, first), patience);
    }

    void profileTabClosingPolicy_data()
    {
        QTest::addColumn<QString>("cause");
        QTest::addColumn<bool>("several");
        QTest::addColumn<bool>("shown");
        for (const QString &cause : {u"self"_s, u"opener"_s, u"kid"_s}) {
            for (const bool several : {false, true}) {
                for (const bool shown : {false, true}) {
                    const auto name = u"%1/%2/%3"_s
                                              .arg(cause, several ? u"several"_s : u"one"_s,
                                                   shown ? u"shown"_s : u"hidden"_s)
                                              .toUtf8();
                    QTest::newRow(name.constData()) << cause << several << shown;
                }
            }
        }
    }

    void profileTabClosingPolicy()
    {
        QFETCH(QString, cause);
        QFETCH(bool, several);
        QFETCH(bool, shown);
        Profiles &p = *m_profiles;
        QVERIFY(p.select(u"Volcano"_s));
        const QUuid id = p.controller.selected();
        const QPointer<QObject> owner = p.owner();
        const QPointer<WindowTabs> tabs = p.tabs();
        QVERIFY(tabs->keepLastTab());
        const TabId opener = tabs->activeTab();
        TabId next = TabListModel::NoTab;
        if (several) {
            if (cause == u"opener")
                tabs->choose(tabs->openLinked(opener, {}));
            else
                tabs->add();
            const TabId ending = tabs->activeTab();
            tabs->add();
            next = cause == u"opener" ? opener : tabs->activeTab();
            tabs->choose(ending);
        }
        const TabId ending = tabs->activeTab();
        const QPointer<PageView> page = p.view();
        QVERIFY(page);
        if (!shown)
            QVERIFY(p.select(u"Ocean"_s));
        const QUuid selected = p.controller.selected();
        const QPointer<QObject> selectedOwner = p.owner();
        const QPointer<PageView> selectedPage = p.view();
        QSignalSpy selection(&p.controller, &ProfilesController::selectedChanged);
        QSignalSpy wanted(p.window, SIGNAL(closeRequested()));
        QSignalSpy active(tabs, &WindowTabs::activeTabChanged);
        QObject guard;
        int frames = 0;
        QQmlExpression presented(qmlContext(owner), owner, u"current !== null && view !== null"_s);
        presented.setNotifyOnValueChanged(true);
        QVERIFY(presented.evaluate().toBool());
        connect(&presented, &QQmlExpression::valueChanged, &guard,
                [&] { QVERIFY(presented.evaluate().toBool()); });
        const auto presentationIsPresent = [&] {
            QVERIFY(owner->property("current").value<QObject *>());
            QVERIFY(owner->property("view").value<PageView *>());
            if (!shown)
                QCOMPARE(p.view(), selectedPage);
        };
        connect(tabs, &WindowTabs::rowsInserted, &guard, presentationIsPresent);
        connect(tabs, &WindowTabs::rowsAboutToBeRemoved, &guard, presentationIsPresent);
        connect(tabs, &WindowTabs::rowsRemoved, &guard, [&] {
            QVERIFY(tabs->rowCount() > 0);
            presentationIsPresent();
        });
        connect(tabs, &WindowTabs::activeTabChanged, &guard, presentationIsPresent);
        connect(p.window, &QQuickWindow::afterAnimating, &guard, [&] {
            ++frames;
            presentationIsPresent();
        });
        if (cause == u"kid")
            tabs->requestClose(ending);
        else
            emit page->closed(true);
        QTRY_COMPARE(tabs->rowOf(ending), -1);
        p.window->update();
        QTRY_VERIFY(frames > 0);
        presentationIsPresent();
        QCOMPARE(tabs->rowCount(), several ? 2 : 1);
        QCOMPARE(active.size(), 1);
        QCOMPARE(wanted.size(), 0);
        QCOMPARE(selection.size(), 0);
        QCOMPARE(p.controller.selected(), selected);
        QCOMPARE(p.owner(), selectedOwner);
        QCOMPARE(owner->property("shown").toBool(), shown);
        if (several)
            QCOMPARE(tabs->activeTab(), next);
        else {
            QVERIFY(tabs->activeTab() != ending);
            QCOMPARE(tabs->index(0).data(TabListModel::TitleRole).toString(), u"New tab"_s);
        }
        if (!shown)
            QCOMPARE(p.view(), selectedPage);
        QCOMPARE(p.sessions.session(id)->state(), ProfileSession::State::Unlocked);
        QCOMPARE(p.browsers.rowCount(), 2);
        QVERIFY(p.window->isVisible());
    }

    void newPageWithdrawsPreparedProfileConsent_data()
    {
        QTest::addColumn<QString>("kind");
        QTest::addColumn<bool>("otherWindow");
        QTest::newRow("document while profile asks") << u"document"_s << false;
        QTest::newRow("popup while profile asks") << u"popup"_s << false;
        QTest::newRow("tab while profile asks") << u"tab"_s << false;
        QTest::newRow("document while window asks") << u"document"_s << true;
        QTest::newRow("popup while window asks") << u"popup"_s << true;
    }

    void newPageWithdrawsPreparedProfileConsent()
    {
        QFETCH(QString, kind);
        QFETCH(bool, otherWindow);
        Profiles &p = *m_profiles;
        const auto cancelled = std::make_shared<int>(0);
        QVERIFY(p.select(u"Volcano"_s));
        const QUuid firstId = p.controller.selected();
        const QPointer<QObject> firstOwner = p.owner();
        const QPointer<WindowTabs> firstTabs = p.tabs();
        const QPointer<PageView> firstPage = p.view();
        QVERIFY(p.select(u"Ocean"_s));
        const QPointer<QObject> secondOwner = p.owner();
        auto *closing = p.browsers.closing();
        std::unique_ptr<Browser> other;
        std::unique_ptr<OpenWindows> windows;
        if (otherWindow) {
            other = std::make_unique<Browser>(m_engine, m_server.address(u"dialogs.html"_s),
                                              QSize(1200, 700));
            const Window asking(other->window);
            QTRY_COMPARE_WITH_TIMEOUT(asking.view->title(), u"Dialogs"_s, patience);
            run(asking.view,
                u"onbeforeunload = event => event.preventDefault();"
                "document.title = 'asks'"_s);
            QTRY_COMPARE(asking.view->title(), u"asks"_s);
            windows = std::make_unique<OpenWindows>();
            windows->add(other->window);
            windows->add(p.window);
            QVERIFY(!p.window->close());
            windows->quit();
            QTRY_COMPARE(closing->phase(), ProfileClosing::Prepared);
            QTRY_COMPARE_WITH_TIMEOUT(asking.view->dialogs()->kind(), PageDialogs::Kind::Close,
                                      patience);
        } else {
            addPendingDownload(p.downloads(), cancelled);
            p.controller.lockAll();
            QTRY_COMPARE(closing->phase(), ProfileClosing::Downloads);
        }
        QTRY_VERIFY(firstOwner && firstOwner->property("agreed").toBool());
        PageView *newPage = firstPage;
        if (kind == u"document") {
            firstPage->open(m_server.address(u"dialogs.html"_s));
        } else if (kind == u"popup") {
            PopupRequest popup{.address = m_server.address(u"dialogs.html"_s), .byUser = true};
            emit firstPage->popupAsked(&popup);
            QCOMPARE(firstTabs->rowCount(), 2);
            newPage = firstOwner->property("view").value<PageView *>();
        } else {
            firstTabs->add();
            newPage = firstOwner->property("view").value<PageView *>();
            QVERIFY(newPage);
            newPage->open(m_server.address(u"dialogs.html"_s));
        }
        QTRY_COMPARE_WITH_TIMEOUT(closing->phase(), ProfileClosing::Idle, patience);
        if (windows)
            QVERIFY(!windows->isQuitting());
        QVERIFY(firstOwner && secondOwner && p.window->isVisible());
        QVERIFY(!firstOwner->property("agreed").toBool());
        QVERIFY(!secondOwner->property("agreed").toBool());
        QCOMPARE(*cancelled, 0);
        QVERIFY(newPage);
        QTRY_COMPARE_WITH_TIMEOUT(newPage->title(), u"Dialogs"_s, patience);
        run(newPage,
            u"onbeforeunload = event => event.preventDefault();"
            "document.title = 'new work asks'"_s);
        QTRY_COMPARE(newPage->title(), u"new work asks"_s);
        p.controller.lockAll();
        QTRY_COMPARE(p.controller.selected(), firstId);
        QTRY_COMPARE_WITH_TIMEOUT(newPage->dialogs()->kind(), PageDialogs::Kind::Close, patience);
        QVERIFY(Window(p.window).press(u"Stay here"_s));
        QTRY_COMPARE(closing->phase(), ProfileClosing::Idle);
        QCOMPARE(p.browsers.rowCount(), 2);
        QCOMPARE(*cancelled, 0);
    }

    void cancelledOwnerRepliesCannotAnswerANewRound()
    {
        Profiles &p = *m_profiles;
        QVERIFY(p.select(u"Volcano"_s));
        QVERIFY(p.open(m_server.address(u"dialogs.html"_s)));
        QVERIFY(p.shows(u"Dialogs"_s));
        const QPointer<QObject> owner = p.owner();
        const QPointer<PageView> page = p.view();
        run(page,
            u"onbeforeunload = event => event.preventDefault();"
            "document.title = 'asks'"_s);
        QTRY_COMPARE(page->title(), u"asks"_s);
        auto *closing = p.browsers.closing();
        p.controller.lockAll();
        QTRY_VERIFY_WITH_TIMEOUT(page && page->dialogs()->kind() == PageDialogs::Kind::Close,
                                 patience);
        const QString oldRound = closing->round();
        closing->cancel();
        QCOMPARE(closing->phase(), ProfileClosing::Idle);
        QCOMPARE(page->dialogs()->kind(), PageDialogs::Kind::None);
        p.controller.lockAll();
        QTRY_VERIFY_WITH_TIMEOUT(page && page->dialogs()->kind() == PageDialogs::Kind::Close,
                                 patience);
        QVERIFY(closing->round() != oldRound);
        QSignalSpy downloads(closing, &ProfileClosing::downloadsRequested);
        QSignalSpy stayed(closing, &ProfileClosing::stayed);
        for (const char *signal : {"pagesReady", "closeReady", "stayed"}) {
            QVERIFY(QMetaObject::invokeMethod(owner, signal, Qt::QueuedConnection,
                                              Q_ARG(QString, oldRound)));
        }
        QCoreApplication::sendPostedEvents();
        QCOMPARE(closing->phase(), ProfileClosing::Pages);
        QCOMPARE(downloads.size(), 0);
        QCOMPARE(stayed.size(), 0);
        QCOMPARE(page->dialogs()->kind(), PageDialogs::Kind::Close);
        QVERIFY(Window(p.window).press(u"Stay here"_s));
        QTRY_COMPARE(closing->phase(), ProfileClosing::Idle);
        QCOMPARE(stayed.size(), 1);
    }

    void newDownloadWithdrawsPreparedProfileConsent_data()
    {
        QTest::addColumn<bool>("otherWindow");
        QTest::addColumn<bool>("endPage");
        QTest::newRow("another profile is asking") << false << false;
        QTest::newRow("another window is asking") << true << false;
        QTest::newRow("native page ends while another window is asking") << true << true;
    }

    void newDownloadWithdrawsPreparedProfileConsent()
    {
        QFETCH(bool, otherWindow);
        QFETCH(bool, endPage);
        Profiles &p = *m_profiles;
        const auto cancelled = std::make_shared<int>(0);
        QVERIFY(p.select(u"Volcano"_s));
        const QUuid firstId = p.controller.selected();
        const QPointer<QObject> firstOwner = p.owner();
        const QPointer<DownloadList> firstDownloads = p.downloads();
        const QPointer<WindowTabs> firstTabs = p.tabs();
        if (endPage) {
            QVERIFY(p.open(m_server.address(u"closing.html"_s)));
            QVERIFY(p.shows(u"Closing"_s));
        }
        const QPointer<PageView> firstPage = p.view();
        const TabId firstTab = firstTabs->activeTab();
        QVERIFY(p.select(u"Ocean"_s));
        const QPointer<QObject> secondOwner = p.owner();
        auto *closing = p.browsers.closing();
        std::unique_ptr<Browser> other;
        std::unique_ptr<OpenWindows> windows;
        if (otherWindow) {
            other = std::make_unique<Browser>(m_engine, m_server.address(u"dialogs.html"_s),
                                              QSize(1200, 700));
            const Window asking(other->window);
            QTRY_COMPARE_WITH_TIMEOUT(asking.view->title(), u"Dialogs"_s, patience);
            run(asking.view,
                u"onbeforeunload = event => event.preventDefault();"
                "document.title = 'asks'"_s);
            QTRY_COMPARE(asking.view->title(), u"asks"_s);
            windows = std::make_unique<OpenWindows>();
            windows->add(other->window);
            windows->add(p.window);
            // Seed the coordinator explicitly: independent of compositor focus.
            QVERIFY(!p.window->close());
            windows->quit();
            QTRY_COMPARE(closing->phase(), ProfileClosing::Prepared);
            QTRY_COMPARE_WITH_TIMEOUT(asking.view->dialogs()->kind(), PageDialogs::Kind::Close,
                                      patience);
        } else {
            addPendingDownload(p.downloads(), cancelled);
            p.controller.lockAll();
            QTRY_COMPARE(closing->phase(), ProfileClosing::Downloads);
            QTRY_VERIFY(firstOwner->property("agreed").toBool());
        }
        QVERIFY(firstOwner->property("agreed").toBool());
        if (endPage) {
            QSignalSpy wanted(p.window, SIGNAL(closeRequested()));
            run(firstPage, u"close()"_s);
            QTRY_VERIFY(firstTabs->activeTab() != firstTab);
            QCOMPARE(firstTabs->rowCount(), 1);
            QCOMPARE(wanted.size(), 0);
            QVERIFY(windows->isQuitting());
        }
        addPendingDownload(firstDownloads, cancelled);
        QTRY_COMPARE(closing->phase(), ProfileClosing::Idle);
        if (windows)
            QVERIFY(!windows->isQuitting());
        QVERIFY(firstOwner && secondOwner && p.window->isVisible());
        QVERIFY(!firstOwner->property("agreed").toBool());
        QVERIFY(!secondOwner->property("agreed").toBool());
        QCOMPARE(firstDownloads->saving(), 1);
        QCOMPARE(*cancelled, 0);
        QCOMPARE(p.browsers.rowCount(), 2);

        p.controller.lockAll();
        QTRY_COMPARE(p.controller.selected(), firstId);
        QVERIFY(Window(p.window).press(u"Stay here"_s));
        QTRY_COMPARE(closing->phase(), ProfileClosing::Idle);
        QCOMPARE(*cancelled, 0);
    }

    void endedProfilePageReplacesItsTab_data()
    {
        QTest::addColumn<bool>("requested");
        QTest::newRow("native retirement") << false;
        QTest::newRow("scripted close") << true;
    }

    void endedProfilePageReplacesItsTab()
    {
        QFETCH(bool, requested);
        Profiles &p = *m_profiles;
        QVERIFY(p.select(u"Volcano"_s));
        WindowTabs *tabs = p.tabs();
        const TabId old = tabs->activeTab();
        const QPointer<PageView> page = p.view();
        QSignalSpy wanted(p.window, SIGNAL(closeRequested()));
        QObject guard;
        bool callbackReturned = false;
        connect(page, &PageView::closed, &guard, [&] {
            QCOMPARE(tabs->activeTab(), old);
            QCOMPARE(tabs->rowCount(), 1);
            callbackReturned = true;
        });
        connect(tabs, &WindowTabs::rowsRemoved, &guard, [&] { QCOMPARE(tabs->rowCount(), 1); });
        emit page->closed(requested);
        QVERIFY(callbackReturned);
        QTRY_VERIFY(tabs->activeTab() != old);
        QCOMPARE(tabs->rowCount(), 1);
        QCOMPARE(wanted.size(), 0);
        QVERIFY(p.window->isVisible());
        QTRY_VERIFY(p.view() && p.view() != page && p.view()->isEmpty());
        QVERIFY(!p.owner()->property("retired").toBool());
    }

    void scriptedProfilePagesEndWithoutClosingTheWindow_data()
    {
        QTest::addColumn<bool>("byOpener");
        QTest::newRow("last page closes itself") << false;
        QTest::newRow("opener closes its popup") << true;
    }

    void scriptedProfilePagesEndWithoutClosingTheWindow()
    {
        QFETCH(bool, byOpener);
        Profiles &p = *m_profiles;
        QVERIFY(p.select(u"Volcano"_s));
        QVERIFY(p.open(m_server.address(u"closing.html"_s)));
        QVERIFY(p.shows(u"Closing"_s));
        const QPointer<PageView> opener = p.view();
        WindowTabs *tabs = p.tabs();
        const TabId original = tabs->activeTab();
        if (byOpener) {
            QTest::mouseClick(p.window, Qt::LeftButton, {}, Window(p.window).place(10, 100));
            run(opener, u"globalThis.child = open('closing.html')"_s);
            QTRY_COMPARE_WITH_TIMEOUT(tabs->rowCount(), 2, patience);
            QTRY_VERIFY(p.view() != opener);
            QVERIFY(p.shows(u"Closing"_s));
        }
        const QPointer<PageView> ending = p.view();
        const TabId old = tabs->activeTab();
        QSignalSpy closed(ending, &PageView::closed);
        QSignalSpy wanted(p.window, SIGNAL(closeRequested()));
        QObject guard;
        connect(tabs, &WindowTabs::rowsRemoved, &guard, [&] { QVERIFY(tabs->rowCount() > 0); });
        if (byOpener)
            run(opener, u"child.close()"_s);
        else
            run(ending, u"close()"_s);
        QTRY_VERIFY_WITH_TIMEOUT(!closed.isEmpty(), patience);
        // The native callback precedes the queued tab replacement. One row is
        // already there when the last page closes, so wait for the old ID to go.
        QTRY_COMPARE(tabs->rowOf(old), -1);
        QCOMPARE(tabs->rowCount(), 1);
        QCOMPARE(wanted.size(), 0);
        QVERIFY(p.window->isVisible());
        QVERIFY(tabs->activeTab() != old);
        if (byOpener) {
            QCOMPARE(tabs->activeTab(), original);
            QCOMPARE(p.view(), opener);
        } else {
            QTRY_VERIFY(p.view() && p.view()->isEmpty());
        }
    }

    void replacingAHiddenProfilePageDiscardsItsOldFrame()
    {
        Profiles &p = *m_profiles;
        QVERIFY(p.select(u"Volcano"_s));
        QVERIFY(p.open(m_server.address(u"pointing.html"_s)));
        QVERIFY(p.shows(u"Pointing"_s));
        const QPointer<PageView> firstPage = p.view();
        const QPointer<LivePage> firstLive = Window(p.window).live();
        SourceModel *firstSource = Window(p.window).source();
        QVERIFY(firstSource);
        const auto frameFold = [&] {
            for (int row = 0; row < firstSource->rowCount(); ++row) {
                if (sourceText({firstSource->rows().at(row)}).contains(u"page inside <iframe>"_s))
                    return firstSource->index(row).data(SourceModel::FoldIdRole).toInt();
            }
            return 0;
        };
        QTRY_VERIFY(frameFold() != 0);
        firstSource->toggleFold(frameFold());
        QTRY_VERIFY(sourceText(firstSource->rows()).contains(u"framed"_s));
        firstLive->notePlace({50, 250});
        firstLive->showPlaceInSource();
        auto *firstStyles = qobject_cast<StyleModel *>(firstLive->stylesModel());
        QVERIFY(firstStyles);
        QTRY_COMPARE(firstStyles->label(), u"b"_s);

        QVERIFY(p.select(u"Ocean"_s));
        QVERIFY(p.open(m_server.address(u"strict.html"_s)));
        QVERIFY(p.shows(u"Strict"_s));
        const auto secondId = p.controller.selected();
        const QPointer<PageView> secondPage = p.view();
        const QPointer<LivePage> secondLive = Window(p.window).live();
        QVERIFY(secondPage->context() != firstPage->context());
        firstPage->open(m_server.address(u"strict.html"_s));
        QTRY_COMPARE_WITH_TIMEOUT(firstPage->title(), u"Strict"_s, patience);
        QCOMPARE(p.controller.selected(), secondId);
        QCOMPARE(p.view(), secondPage);
        QCOMPARE(Window(p.window).live(), secondLive);
        QVERIFY(p.select(u"Volcano"_s));
        QVERIFY(p.shows(u"Strict"_s));
        QCOMPARE(p.view(), firstPage);
        QCOMPARE(Window(p.window).live(), firstLive);
        QCOMPARE(firstSource->rowCount() > 0, true);
        QVERIFY(!sourceText(firstSource->rows()).contains(u"framed"_s));
        QVERIFY(firstStyles->label() != u"b"_s);
    }

    void lockRetirementRemovesPrivateStaging()
    {
        Profiles &p = *m_profiles;
        QVERIFY(p.select(u"Volcano"_s));
        QTemporaryDir destination;
        QVERIFY(destination.isValid());
        const QPointer<DownloadList> list = new DownloadList({destination.path()}, p.owner());
        const auto cancel = qScopeGuard([list] {
            if (list)
                list->cancelAll();
        });
        QVERIFY(p.owner()->setProperty("downloads", QVariant::fromValue(list.data())));
        QVERIFY(p.open(m_server.address(u"strict.html"_s)));
        QVERIFY(p.shows(u"Strict"_s));
        runWhenDrawn(p.view(),
                     u"location.href = '%1'"_s.arg(m_files.address(u"/slow"_s).toString()));
        QTRY_COMPARE_WITH_TIMEOUT(list->rowCount(), 1, patience);
        const auto download = list->index(0).data(DownloadList::IdRole).toLongLong();
        list->save(download, u"unfinished.bin"_s, 0);
        QTRY_COMPARE(list->saving(), 1);
        const auto entries = [&] {
            return QDir(destination.path())
                    .entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
        };
        QCOMPARE(entries().size(), 1);
        QVERIFY(entries().first().startsWith(u".wakaba-"_s));
        const QString staging = QDir(destination.path()).filePath(entries().first());
        QVERIFY(QFileInfo(staging).isDir());
        QTRY_VERIFY(!QDir(staging)
                             .entryList(QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot)
                             .isEmpty());
        QVERIFY(!QFileInfo::exists(QDir(destination.path()).filePath(u"unfinished.bin"_s)));
        const QPointer<PageView> page = p.view();
        const QUuid id = p.controller.selected();
        QObject guard;
        bool checked = false;
        connect(&p.backend, &AlloyProfileBackend::contextChanged, &guard,
                [&](const QUuid &changed) {
                    if (changed != id || p.backend.context(id))
                        return;
                    checked = true;
                    QVERIFY(!list || (list->rowCount() == 0 && list->saving() == 0));
                    QVERIFY(!page || (page->context() == nullptr && page->address().isEmpty()));
                });
        p.controller.lock();
        QVERIFY(Window(p.window).press(u"Close"_s));
        QTRY_VERIFY(checked);
        QTRY_VERIFY_WITH_TIMEOUT(!QFileInfo::exists(staging), 2 * patience);
        QTRY_COMPARE_WITH_TIMEOUT(p.sessions.session(id)->state(), ProfileSession::State::Locked,
                                  2 * patience);
        QCOMPARE(entries(), QStringList());
        QCOMPARE(p.browsers.rowCount(), 1);
    }

    void persistentCookieSurvivesLockAndSessionCookieEnds_data()
    {
        QTest::addColumn<QString>("cookieAttributes");
        QTest::addColumn<bool>("remembered");
        QTest::newRow("persistent-survives") << u"; Max-Age=86400"_s << true;
        QTest::newRow("session-ends-with-context") << QString() << false;
    }

    void persistentCookieSurvivesLockAndSessionCookieEnds()
    {
        QFETCH(QString, cookieAttributes);
        QFETCH(bool, remembered);
        Profiles &p = *m_profiles;
        QVERIFY(p.select(u"Volcano"_s));
        const QUuid id = p.controller.selected();
        QVERIFY(p.open(m_server.address(u"strict.html"_s)));
        QVERIFY(p.shows(u"Strict"_s));
        run(p.view(),
            u"document.cookie = 'profile_lock_proof=remembered; Path=/%1';"
            "document.title = document.cookie"_s.arg(cookieAttributes));
        QTRY_VERIFY(p.view()->title().contains(u"profile_lock_proof=remembered"_s));
        p.controller.lock();
        QTRY_COMPARE_WITH_TIMEOUT(p.sessions.session(id)->state(), ProfileSession::State::Locked,
                                  patience);
        QVERIFY(!p.view());
        QVERIFY(p.sessions.session(id)->unlock(testPassword()));
        QTRY_COMPARE_WITH_TIMEOUT(p.browsers.rowCount(), 2, patience);
        QVERIFY(p.select(u"Volcano"_s));
        QCOMPARE(p.tabs()->rowCount(), 1);
        QVERIFY(p.open(m_server.address(u"strict.html"_s)));
        QVERIFY(p.shows(u"Strict"_s));
        run(p.view(), u"document.title = 'cookie-read:' + document.cookie"_s);
        QTRY_VERIFY(p.view()->title().startsWith(u"cookie-read:"_s));
        QCOMPARE(p.view()->title().contains(u"profile_lock_proof=remembered"_s), remembered);
    }

    void pageAndDownloadRefusalsResetConsentAcrossProfiles()
    {
        Profiles &p = *m_profiles;
        QList<QPointer<PageView>> pages;
        QList<QUuid> ids;
        for (const QString &handle : {u"Volcano"_s, u"Ocean"_s}) {
            QVERIFY(p.select(handle));
            QVERIFY(p.open(m_server.address(u"dialogs.html"_s)));
            QVERIFY(p.shows(u"Dialogs"_s));
            run(p.view(),
                u"onbeforeunload = event => event.preventDefault(); document.title = 'asks'"_s);
            QTRY_COMPARE(p.view()->title(), u"asks"_s);
            pages << p.view();
            ids << p.controller.selected();
        }
        QVERIFY(p.select(u"Volcano"_s));
        const auto cancelled = std::make_shared<bool>(false);
        const auto download = p.downloads()->add(
                {u"unfinished.bin"_s, -1,
                 [](const QString &, const QString &) -> std::variant<QString, SaveProblem> {
                     return QStringLiteral("/test/unfinished.bin");
                 },
                 [cancelled] { *cancelled = true; }});
        p.downloads()->save(download, u"unfinished.bin"_s, 0);
        auto *closing = p.browsers.closing();
        QSignalSpy askedDownloads(closing, &ProfileClosing::downloadsRequested);
        p.controller.lockAll();
        QTRY_COMPARE(pages[0]->dialogs()->kind(), PageDialogs::Kind::Close);
        QCOMPARE(p.controller.selected(), ids[0]);
        QCOMPARE(askedDownloads.size(), 0);
        pages[0]->dialogs()->accept();
        QTRY_COMPARE(pages[1]->dialogs()->kind(), PageDialogs::Kind::Close);
        QCOMPARE(p.controller.selected(), ids[1]);
        pages[1]->dialogs()->dismiss();
        QTRY_COMPARE(closing->phase(), ProfileClosing::Idle);
        QCOMPARE(p.browsers.rowCount(), 2);
        QVERIFY(!*cancelled);

        p.controller.lockAll();
        QTRY_COMPARE(pages[0]->dialogs()->kind(), PageDialogs::Kind::Close);
        pages[0]->dialogs()->accept();
        QTRY_COMPARE(pages[1]->dialogs()->kind(), PageDialogs::Kind::Close);
        pages[1]->dialogs()->accept();
        QTRY_COMPARE(askedDownloads.size(), 1);
        QCOMPARE(p.controller.selected(), ids[0]);
        QCOMPARE(p.browsers.rowCount(), 2);
        QVERIFY(!*cancelled);
        QVERIFY(Window(p.window).press(u"Stay here"_s));
        QTRY_COMPARE(closing->phase(), ProfileClosing::Idle);
        for (const auto &id : ids)
            QCOMPARE(p.sessions.session(id)->state(), ProfileSession::State::Unlocked);
        QVERIFY(!*cancelled);

        p.controller.lockAll();
        QTRY_COMPARE(pages[0]->dialogs()->kind(), PageDialogs::Kind::Close);
        pages[0]->dialogs()->accept();
        QTRY_COMPARE(pages[1]->dialogs()->kind(), PageDialogs::Kind::Close);
        pages[1]->dialogs()->accept();
        QVERIFY(Window(p.window).press(u"Close"_s));
        QTRY_VERIFY_WITH_TIMEOUT(p.sessions.allLocked(), patience);
        QVERIFY(*cancelled);
    }

    void lockAllCollectsDownloadsBeforeRetiringAnyOwner()
    {
        Profiles &p = *m_profiles;
        QList<QPointer<QObject>> owners;
        QList<QPointer<DownloadList>> lists;
        const auto cancelled = std::make_shared<QList<bool>>(QList<bool>{false, false});
        int row = 0;
        for (const QString &handle : {u"Volcano"_s, u"Ocean"_s}) {
            QVERIFY(p.select(handle));
            owners << p.owner();
            lists << p.downloads();
            const int which = row++;
            const auto id = p.downloads()->add(
                    {u"unfinished.bin"_s, -1,
                     [](const QString &, const QString &) -> std::variant<QString, SaveProblem> {
                         return QStringLiteral("/test/unfinished.bin");
                     },
                     [cancelled, which] { (*cancelled)[which] = true; }});
            p.downloads()->save(id, u"unfinished.bin"_s, 0);
        }
        auto *closing = p.browsers.closing();
        QSignalSpy pages(closing, &ProfileClosing::pagesRequested);
        QSignalSpy downloads(closing, &ProfileClosing::downloadsRequested);
        p.controller.lockAll();
        QTRY_COMPARE(downloads.size(), 1);
        QCOMPARE(pages.size(), 2);
        QCOMPARE(p.browsers.rowCount(), 2);
        QCOMPARE(*cancelled, QList<bool>({false, false}));
        QQuickItem *question = nullptr;
        QTRY_VERIFY(question = Window(p.window).itemWith("objectName", u"closingQuestion"_s));
        QVERIFY(QMetaObject::invokeMethod(question, "accepted", Q_ARG(QString, QString())));
        QTRY_COMPARE(downloads.size(), 2);
        QCOMPARE(p.browsers.rowCount(), 2);
        QCOMPARE(*cancelled, QList<bool>({false, false}));
        QTRY_VERIFY(question = Window(p.window).itemWith("objectName", u"closingQuestion"_s));
        // A refusal must reset the earlier agreement without cancelling either file.
        QVERIFY(QMetaObject::invokeMethod(question, "dismissed"));
        QTRY_COMPARE(closing->phase(), ProfileClosing::Idle);
        QCOMPARE(p.browsers.rowCount(), 2);
        QCOMPARE(*cancelled, QList<bool>({false, false}));
        for (const auto &owner : owners)
            QVERIFY(owner && !owner->property("agreed").toBool());

        p.controller.lockAll();
        QTRY_COMPARE(downloads.size(), 3);
        QTRY_VERIFY(question = Window(p.window).itemWith("objectName", u"closingQuestion"_s));
        QVERIFY(QMetaObject::invokeMethod(question, "accepted", Q_ARG(QString, QString())));
        QTRY_COMPARE(downloads.size(), 4);
        QTRY_VERIFY(question = Window(p.window).itemWith("objectName", u"closingQuestion"_s));
        QVERIFY(QMetaObject::invokeMethod(question, "accepted", Q_ARG(QString, QString())));
        QTRY_COMPARE(p.browsers.rowCount(), 0);
        QCOMPARE(*cancelled, QList<bool>({true, true}));
        QTRY_VERIFY_WITH_TIMEOUT(p.sessions.allLocked(), patience);
        QTRY_COMPARE(closing->phase(), ProfileClosing::Idle);
    }

    void retirementClearsPageDraftSourceAndTitleBeforeBackendContextEnds()
    {
        Profiles &p = *m_profiles;
        QVERIFY(p.select(u"Volcano"_s));
        QVERIFY(p.open(m_server.address(u"strict.html"_s)));
        QVERIFY(p.shows(u"Strict"_s));
        QAccessibleInterface *accessible = QAccessible::queryAccessibleInterface(p.window);
        QVERIFY(accessible);
        QVERIFY(accessibleText(accessible).join(u'\n').contains(u"Strict"_s));
        p.draft(u"private-unfinished-address"_s);
        const QPointer<QQuickItem> addressField = p.field();
        QVERIFY(addressField);
        const QPointer<QObject> owner = p.owner();
        const QPointer<PageView> page = p.view();
        const QPointer<LivePage> source = p.window->property("livePage").value<LivePage *>();
        const QUuid id = p.controller.selected();
        bool checked = false;
        QObject guard;
        connect(&p.backend, &AlloyProfileBackend::contextChanged, &guard,
                [&](const QUuid &changed) {
                    if (changed != id || p.backend.context(id))
                        return;
                    checked = true;
                    QVERIFY(!p.view());
                    QCOMPARE(p.window->title(), u"Wakaba"_s);
                    QVERIFY(!addressField || addressField->property("text").toString().isEmpty());
                    QVERIFY(source.isNull());
                    if (page) {
                        QVERIFY(page->address().isEmpty());
                        QVERIFY(page->shownAddress().isEmpty());
                        QVERIFY(page->title().isEmpty());
                        QCOMPARE(page->context(), nullptr);
                    }
                    if (owner) {
                        QVERIFY(owner->property("retired").toBool());
                        QCOMPARE(owner->property("tabs").value<WindowTabs *>()->rowCount(), 0);
                        QCOMPARE(owner->property("downloads").value<DownloadList *>()->rowCount(),
                                 0);
                    }
                    const QString texts =
                            accessibleText(QAccessible::queryAccessibleInterface(p.window))
                                    .join(u'\n');
                    QVERIFY(!texts.contains(u"private-unfinished-address"_s));
                    QVERIFY(!texts.contains(u"Strict"_s));
                    QVERIFY(!texts.contains(u"strict.html"_s));
                });
        p.controller.lock();
        QTRY_VERIFY_WITH_TIMEOUT(p.sessions.session(id)->state() == ProfileSession::State::Locked,
                                 patience);
        QVERIFY(checked);
        QTRY_VERIFY(owner.isNull());
        QCOMPARE(p.browsers.rowCount(), 1);
        const QString output = qEnvironmentVariable("WAKABA_PROFILE_LOCK_CAPTURE");
        if (!output.isEmpty()) {
            QVERIFY(QDir().mkpath(output));
            QVERIFY(capture(p.window, output, {1440, 900}, u"locked-profile"_s));
            QVERIFY(capture(p.window, output, {900, 600}, u"locked-profile"_s));
        }
    }

    void init()
    {
        QTest::failOnWarning(QRegularExpression(u".*TypeError.*"_s));
        m_profiles = std::make_unique<Profiles>(m_engine, m_server);
        QVERIFY(m_profiles->directory.isValid());
        QVERIFY(m_profiles->create());
        QVERIFY(m_profiles->show());
    }
    void cleanup()
    {
        QVERIFY(m_profiles->finish());
        m_profiles.reset();
        QTRY_VERIFY_WITH_TIMEOUT(pageProcesses().size() <= 1, patience);
    }

    void exactContextsAndGenerations()
    {
        Profiles &p = *m_profiles;
        QSignalSpy reset(&p.browsers, &QAbstractItemModel::modelReset);
        QVERIFY(p.select(u"Volcano"_s));
        const QUuid first = p.controller.selected();
        const QPointer<QObject> oldOwner = p.owner();
        const QString generation = oldOwner->property("generation").toString();
        QCOMPARE(oldOwner->property("context").value<BrowsingContext *>(),
                 p.backend.context(first));
        QVERIFY(p.select(u"Ocean"_s));
        const QPointer<QObject> secondOwner = p.owner();
        QCOMPARE(secondOwner->property("context").value<BrowsingContext *>(),
                 p.backend.context(p.controller.selected()));
        QVERIFY(secondOwner != oldOwner);
        QSignalSpy changed(p.window, SIGNAL(currentOwnerChanged()));
        QVERIFY(p.sessions.session(first)->lock(ProfileSession::LockReason::Kid));
        QTRY_COMPARE(p.browsers.rowCount(), 1);
        QTRY_VERIFY(oldOwner.isNull());
        QCOMPARE(p.owner(), secondOwner.data());
        QCOMPARE(changed.size(), 0);
        QTRY_VERIFY(p.sessions.session(first)->state() == ProfileSession::State::Locked);
        QVERIFY(p.sessions.session(first)->unlock(testPassword()));
        QTRY_COMPARE_WITH_TIMEOUT(p.browsers.rowCount(), 2, patience);
        QVERIFY(p.select(u"Volcano"_s));
        QVERIFY(p.owner()->property("generation").toString() != generation);
        QCOMPARE(p.tabs()->rowCount(), 1);
        QVERIFY(p.view()->isEmpty());
        QVERIFY(p.select(u"Ocean"_s));
        QCOMPARE(p.owner(), secondOwner.data());
        QCOMPARE(reset.size(), 0);
    }

    void switchingKeepsTabsAndDrafts()
    {
        Profiles &p = *m_profiles;
        QVERIFY(p.select(u"Volcano"_s));
        QVERIFY(p.open(m_server.address(u"volcano.html"_s)));
        QVERIFY(p.shows(u"Volcanoes"_s));
        p.tabs()->add();
        QVERIFY(p.open(m_server.address(u"strict.html"_s)));
        QVERIFY(p.shows(u"Strict"_s));
        const QPointer<QObject> first = p.owner();
        const QPointer<PageView> firstPage = p.view();
        const QPointer<DownloadList> firstDownloads = p.downloads();
        p.draft(u"first unfinished"_s);
        const QString firstDraft = p.draft();
        QVERIFY(p.select(u"Ocean"_s));
        QCOMPARE(p.tabs()->rowCount(), 1);
        QVERIFY(p.view()->isEmpty());
        QVERIFY(p.downloads() != firstDownloads);
        QVERIFY(p.open(m_server.address(u"volcano.html"_s)));
        QVERIFY(p.shows(u"Volcanoes"_s));
        p.draft(u"second unfinished"_s);
        const QString secondDraft = p.draft();
        const QPointer<QObject> second = p.owner();
        const QPointer<PageView> secondPage = p.view();
        QVERIFY(p.select(u"Volcano"_s));
        QCOMPARE(p.owner(), first.data());
        QCOMPARE(p.tabs()->rowCount(), 2);
        QCOMPARE(p.view(), firstPage.data());
        QCOMPARE(p.downloads(), firstDownloads.data());
        QCOMPARE(p.draft(), firstDraft);
        QVERIFY(!secondPage->hasActiveFocus());
        QVERIFY(p.select(u"Ocean"_s));
        QCOMPARE(p.owner(), second.data());
        QCOMPARE(p.view(), secondPage.data());
        QCOMPARE(p.draft(), secondDraft);
        QVERIFY(!firstPage->hasActiveFocus());
    }

    void sourcePlaceSurvivesSwitching()
    {
        Profiles &p = *m_profiles;
        QVERIFY(p.select(u"Volcano"_s));
        QVERIFY(p.open(m_server.address(u"long.html"_s)));
        QTRY_VERIFY_WITH_TIMEOUT(!p.view()->isLoading() && Window(p.window).source()
                                         && Window(p.window).source()->rowCount() > 20,
                                 patience);
        auto *lines = findItem(p.window->contentItem(), [](QQuickItem *item) {
            return item->objectName() == "sourceLines";
        });
        QVERIFY(lines);
        QVERIFY(lines->setProperty("contentY", 251.25));
        QTRY_VERIFY(lines->property("contentY").toReal() > 200);
        const qreal place = lines->property("contentY").toReal();
        const QPointer<SourceModel> source = Window(p.window).source();
        QVERIFY(p.select(u"Ocean"_s));
        QVERIFY(p.open(m_server.address(u"strict.html"_s)));
        QVERIFY(p.shows(u"Strict"_s));
        QVERIFY(p.select(u"Volcano"_s));
        QCOMPARE(Window(p.window).source(), source.data());
        QTRY_COMPARE(qRound(lines->property("contentY").toReal() * 4), qRound(place * 4));
    }

    void hiddenPopupsStayWithTheirOwner()
    {
        Profiles &p = *m_profiles;
        QVERIFY(p.select(u"Volcano"_s));
        QVERIFY(p.open(m_server.address(u"popups.html"_s)));
        QVERIFY(p.shows(u"Popups"_s));
        const QPointer<WindowTabs> firstTabs = p.tabs();
        const QPointer<PageView> first = p.view();
        // DevTools' userGesture flag alone must not mint a browser click.
        // A real click arms the existing one-popup allowance before switching.
        QTest::mouseClick(p.window, Qt::LeftButton, {}, Window(p.window).place(10, 350));
        QVERIFY(p.select(u"Ocean"_s));
        const QPointer<PageView> second = p.view();
        run(first, u"window.open('/volcano.html', '_blank')"_s);
        QTRY_COMPARE_WITH_TIMEOUT(firstTabs->rowCount(), 2, patience);
        QCOMPARE(p.tabs()->rowCount(), 1);
        QCOMPARE(p.view(), second.data());
        QVERIFY(second->isEmpty());
        QVERIFY(p.select(u"Volcano"_s));
        QVERIFY(p.shows(u"Volcanoes"_s));
        QCOMPARE(p.view()->context(), p.backend.context(p.controller.selected()));
    }

    void hiddenQuestionsWaitForSelection()
    {
        Profiles &p = *m_profiles;
        QVERIFY(p.select(u"Volcano"_s));
        QVERIFY(p.open(m_server.address(u"dialogs.html"_s)));
        QVERIFY(p.shows(u"Dialogs"_s));
        const QPointer<PageView> first = p.view();
        QVERIFY(p.select(u"Ocean"_s));
        run(first, u"alert('Only Volcano')"_s);
        QTRY_COMPARE_WITH_TIMEOUT(first->dialogs()->kind(), PageDialogs::Kind::Alert, patience);
        QVERIFY(!first->hasActiveFocus());
        QCOMPARE(p.controller.handle(), u"Ocean"_s);
        QVERIFY(p.select(u"Volcano"_s));
        QTRY_VERIFY(Window(p.window).button(u"OK"_s));
        QVERIFY(Window(p.window).button(u"OK"_s)->hasActiveFocus());
        first->dialogs()->accept();
    }

    void downloadsStayWithTheirOwner()
    {
        Profiles &p = *m_profiles;
        QVERIFY(p.select(u"Volcano"_s));
        QVERIFY(p.open(m_server.address(u"volcano.html"_s)));
        QVERIFY(p.shows(u"Volcanoes"_s));
        const QPointer<DownloadList> first = p.downloads();
        const QString address = m_files.address(u"/slow"_s).toString();
        runWhenDrawn(p.view(), u"location.href = '%1'"_s.arg(address));
        QTRY_COMPARE_WITH_TIMEOUT(first->rowCount(), 1, patience);
        QQmlListReference notices(p.owner(), "notices");
        QVERIFY(notices.isValid());
        QCOMPARE(notices.count(), 2);
        const QPointer<QQuickItem> strips = qobject_cast<QQuickItem *>(notices.at(1));
        QVERIFY(strips);
        QQuickItem *strip = nullptr;
        QTRY_VERIFY_WITH_TIMEOUT((strip = downloadStrip(strips)), patience);
        QVERIFY(QMetaObject::invokeMethod(strip, "otherFolderRequested"));
        QTRY_VERIFY(strips->property("choosing").value<QObject *>() != nullptr);
        QVERIFY(p.select(u"Ocean"_s));
        QVERIFY(strips);
        QCOMPARE(strips->property("choosing").value<QObject *>(), nullptr);
        QVERIFY(!strips->isVisible() || strips->window() != p.window);
        QCOMPARE(p.downloads()->rowCount(), 0);
        QCOMPARE(first->rowCount(), 1);
        QVERIFY(p.select(u"Volcano"_s));
        QCOMPARE(p.downloads(), first.data());
        QCOMPARE(p.downloads()->rowCount(), 1);
        first->cancelAll();
    }

    void twoUnlockedProfiles()
    {
        Profiles &p = *m_profiles;
        QVERIFY(p.select(u"Volcano"_s));
        QVERIFY(p.open(m_server.address(u"volcano.html"_s)));
        QVERIFY(p.shows(u"Volcanoes"_s));
        QVERIFY(p.select(u"Ocean"_s));
        QVERIFY(p.open(m_server.address(u"strict.html"_s)));
        QVERIFY(p.shows(u"Strict"_s));
        QVERIFY(p.select(u"Volcano"_s));
        QVERIFY(p.shows(u"Volcanoes"_s));
        QCOMPARE(p.browsers.rowCount(), 2);
        QVERIFY(!p.controller.isLocked());
        QCOMPARE(p.window->title(), u"Volcanoes - Wakaba"_s);
        const QString output = qEnvironmentVariable("WAKABA_PROFILE_CAPTURE");
        if (!output.isEmpty()) {
            QVERIFY(QDir().mkpath(output));
            QVERIFY(capture(p.window, output, {1440, 900}));
            QVERIFY(capture(p.window, output, {900, 600}));
        }
    }

private:
    Engine &m_engine;
    PageServer m_server;
    FileServer m_files;
    std::unique_ptr<Profiles> m_profiles;
};

WAKABA_BROWSER_TEST_MAIN(TestProfileTabs)
#include "tst_profiletabs.moc"
