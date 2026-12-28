// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "windowfortests.h"

#include "alloyprofilebackend.h"
#include "contexts_p.h"
#include "fileserver.h"
#include "listswatcher.h"
#include "profilebrowsers.h"
#include "profilescontroller.h"
#include "profilesessions.h"
#include "windowtabs.h"

#include <QAbstractItemModelTester>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QQmlComponent>
#include <QQmlListReference>
#include <QRegularExpression>
#include <QTemporaryDir>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

Password testPassword()
{
    QString text = u"profile switching test password"_s;
    return Password::take(text);
}

QQuickItem *downloadStrip(QQuickItem *strips)
{
    return findItem(strips, [](QQuickItem *item) {
        return item->metaObject()->indexOfSignal("otherFolderRequested()") >= 0;
    });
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
        return QTest::qWaitFor([&] { return sessions.allLocked(); }, patience);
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
    bool shows(const QString &title) const
    {
        const bool ready = QTest::qWaitFor(
                [&] {
                    const Window shown(window);
                    return view() && view()->title() == title && !view()->isLoading()
                            && shown.source() && shown.source()->rowCount() > 0;
                },
                patience);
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
};

bool capture(QQuickWindow *window, const QString &directory, const QSize &size)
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
                    u"two-unlocked-%1x%2.png"_s.arg(size.width()).arg(size.height())));
}

} // namespace

class TestProfileTabs : public QObject
{
    Q_OBJECT

public:
    explicit TestProfileTabs(Engine &engine) : m_engine(engine) { }

private slots:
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
