// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "browserfortests.h"
#include "alloyprofilebackend.h"
#include "encryptedprofile.h"
#include "idtext.h"
#include "pageview.h"
#include "profilepagepatience.h"
#include "profilesettingseditor.h"
#include "siterecordsmodel.h"

#include <QTemporaryDir>
#include <QImage>
#include <QThreadPool>
#include <QQmlProperty>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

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

} // namespace

class TestRecordsPages : public QObject
{
    Q_OBJECT

public:
    TestRecordsPages(Engine &engine, CefRefPtr<AlloyProfile> &native)
        : m_engine(engine), m_native(native)
    {
    }

private:
    Engine &m_engine;
    CefRefPtr<AlloyProfile> &m_native;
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
        m_id = QUuid::createUuid();
        m_folder = m_home.filePath(idToText(m_id));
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
        QVERIFY(m_records->index(0).data(SiteRecordsModel::LastVisit).toDateTime().isValid());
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
        QVERIFY(waitFor([&] { return text(u"30 minutes"_s); }));
        click(text(u"30 minutes"_s));
        QCOMPARE(m_settings->lockMinutes(), 30);
        // The setting switch contains the event-receiving template button.
        auto *toggle = findControl(m_window->contentItem(),
                                   u"Show a notice when a site tries to open another page."_s);
        QVERIFY(toggle);
        click(toggle);
        QVERIFY(!m_settings->popupNotice());
        QVERIFY(!QQmlProperty(toggle, u"Accessible.checked"_s, qmlContext(toggle)).read().toBool());
        QVERIFY(!m_engine.profiles()->settings(m_id)->popupNotice);
        QVERIFY(!text(u"Global settings"_s));
        QVERIFY(!text(
                u"Lock when the computer sleeps, the screen locks or someone switches users."_s));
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
        QCOMPARE(fresh.lockMinutes(), 30);
        QVERIFY(!fresh.popupNotice());
        // The old components never regain their old unlock's rights.
        m_settings->setLockMinutes(1);
        QCOMPARE(toMinutes(m_engine.profiles()->settings(m_id)->autoLock.time), 30);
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
        QCOMPARE(m_records->forgettingSite(), u"127.0.0.1"_s);
        QCOMPARE(m_records->rowCount(), 1);
        QVERIFY(waitFor([&] {
            return first.has_value() && m_records->progress() == 0 && m_records->rowCount() == 0;
        }));
        QVERIFY(*first);
    }

    void idleChoiceTakesEffectInTheEngine()
    {
        m_settings->setLockMinutes(1);
        QCOMPARE(m_settings->lockMinutes(), 1);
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
    AlloyCalls calls = AlloyCalls::real();
    calls.makeContext = [&, make = calls.makeContext](CefRefPtr<AlloyProfile> profile,
                                                      AlloyCalls::ContextReady ready) {
        make(profile, [&, profile, ready](bool ok, CefRefPtr<CefRequestContext> context) {
            if (ok)
                native = profile;
            ready(ok, context);
        });
    };
    Engine engine(std::make_unique<AlloyProfileBackend>(calls, ProfileTimes()));
    if (!engine.start(argc, argv))
        return 1;
    TestRecordsPages test(engine, native);
    const int result = QTest::qExec(&test, argc, argv);
    native = nullptr;
    return result;
}

#include "tst_recordspages.moc"
