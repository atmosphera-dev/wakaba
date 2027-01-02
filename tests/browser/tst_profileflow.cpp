// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profilewindowfortests.h"

#include "alloyprofilebackend.h"
#include "browserwindows.h"
#include "downloadlist.h"
#include "windowtabs.h"

#include <QFile>
#include <QPointer>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QWindow>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {
// Native I/O may outlive an initial unfinished-lock answer.
constexpr int profilePatience = 60000;
} // namespace

class TestProfileFlow : public QObject
{
    Q_OBJECT

public:
    explicit TestProfileFlow(Engine &engine) : m_engine(engine) { }

private:
    ProfilesController *controller() const { return m_opened->controller(); }
    ProfileSessions *sessions() const { return m_windows->sessions(); }
    WindowTabs *tabs() const { return m_window->property("tabs").value<WindowTabs *>(); }
    PageView *view() const { return m_window->property("view").value<PageView *>(); }

    void openFirst()
    {
        m_opened = m_windows->openInitial();
        m_window = m_opened ? m_opened->window() : nullptr;
    }
    bool create(const QString &password)
    {
        if (!beginProfile(m_window, u"Volcano"_s, password))
            return false;
        if (controller()->createAttempt() != ProfilesController::CreateWorking
            || !Window(m_window).button(u"Creating..."_s))
            return false;
        return waitFor([&] {
            return m_opened->entries()->kind() == WindowEntries::Profile
                    && !controller()->isLocked() && view() && tabs();
        });
    }

private slots:
    void init()
    {
        QTest::failOnWarning(QRegularExpression(u".*TypeError.*"_s));
        QTest::failOnWarning(QRegularExpression(u".*No such signal.*"_s));
        m_directory = std::make_unique<QTemporaryDir>();
        QVERIFY(m_directory->isValid());
        m_windows = std::make_unique<BrowserWindows>(&m_engine, m_directory->path());
        openFirst();
        QVERIFY(m_window);
        Browser(m_window).resize({1440, 900});
        QVERIFY(QTest::qWaitForWindowExposed(m_window));
    }

    void cleanup()
    {
        sessions()->lockAll(ProfileSession::LockReason::Closing);
        QVERIFY(waitFor([&] { return sessions()->allLocked(); }, profilePatience));
        m_windows.reset();
        m_directory.reset();
        QTRY_VERIFY_WITH_TIMEOUT(pageProcesses().size() <= 1, patience);
    }

    void firstStart()
    {
        QVERIFY(!controller()->hasProfiles());
        QVERIFY(Window(m_window).button(u"Create a profile"_s));
        QCOMPARE(m_windows->windows().size(), 1);
        QVERIFY(!QFile::exists(m_directory->filePath(u"profiles.json"_s)));
    }

    void quitRollsBackAcrossProfilesAndANoProfileWindow()
    {
        QVERIFY(create(u"profile-quit-test"_s));
        const QUuid profile = controller()->selected();
        const QPointer<QQuickWindow> other = m_windows->open()->window();
        QVERIFY(QTest::qWaitForWindowExposed(other));
        auto *downloads = other->property("downloads").value<DownloadList *>();
        QVERIFY(downloads);
        const auto cancelled = std::make_shared<bool>(false);
        const auto id = downloads->add(
                {u"unfinished.bin"_s, -1,
                 [](const QString &, const QString &) -> std::variant<QString, SaveProblem> {
                     return QStringLiteral("/test/unfinished.bin");
                 },
                 [cancelled] { *cancelled = true; }});
        downloads->save(id, u"unfinished.bin"_s, 0);
        m_window->requestActivate();
        QTRY_VERIFY(m_window->isActive());
        QSignalSpy asked(m_windows->closing(), &EntryClosing::downloadsRequested);
        m_windows->quit();
        // The profile has agreed when the other window is asked.
        QTRY_VERIFY(!asked.isEmpty());
        QTRY_VERIFY(Window(other).button(u"Stay here"_s));
        QCOMPARE(sessions()->session(profile)->state(), ProfileSession::State::Unlocked);
        QVERIFY(view());
        QVERIFY(!*cancelled);
        QVERIFY(Window(other).press(u"Stay here"_s));
        QTRY_VERIFY(!m_windows->closing()->isAsking());
        QCOMPARE(sessions()->session(profile)->state(), ProfileSession::State::Unlocked);
        QVERIFY(view());
        QVERIFY(!*cancelled);
        QSignalSpy allClosed(m_windows.get(), &BrowserWindows::allClosed);
        m_windows->quit();
        QVERIFY(Window(other).press(u"Close"_s));
        QTRY_COMPARE_WITH_TIMEOUT(allClosed.size(), 1, patience);
        QVERIFY(*cancelled);
        QVERIFY(sessions()->allLocked());
    }

    void realCreateAndFreshUnlock()
    {
        QVERIFY(create(u"caf\u00e9-profile-test"_s));
        QCOMPARE(controller()->handle(), u"Volcano"_s);
        QCOMPARE(tabs()->rowCount(), 1);
        QVERIFY(view()->isStartPage() || view()->isEmpty());
        QCOMPARE(view()->context(), m_engine.profiles()->context(controller()->selected()));
        const QUuid id = controller()->selected();
        const EntryId entry = m_opened->entries()->selectedEntry();
        sessions()->lockAll(ProfileSession::LockReason::Kid);
        QVERIFY(waitFor([&] { return sessions()->allLocked() && !view(); }, profilePatience));
        QVERIFY(submitUnlock(m_window, u"wrong-profile-test"_s));
        QVERIFY(waitFor([&] {
            return controller()->unlockAttempt() == ProfilesController::UnlockRefused;
        }));
        QVERIFY(!view());
        // The shared NFC path accepts the equivalent input-method spelling.
        QVERIFY(submitUnlock(m_window, u"cafe\u0301-profile-test"_s));
        QVERIFY(waitFor([&] { return !controller()->isLocked() && view() && tabs(); }));
        QCOMPARE(controller()->selected(), id);
        QCOMPARE(tabs()->rowCount(), 1);
        QVERIFY(view()->isStartPage() || view()->isEmpty());
        QVERIFY(m_opened->entries()->selectedEntry() != entry);
    }

    void anotherWindowAfterTheLast()
    {
        QVERIFY(create(u"profile-reopen-test"_s));
        const QUuid id = controller()->selected();
        const QPointer<QQuickWindow> old = m_window;
        QVERIFY(!m_window->close());
        QTRY_VERIFY_WITH_TIMEOUT(old.isNull(), profilePatience);
        QVERIFY(sessions()->allLocked());
        openFirst();
        QVERIFY(m_window);
        QVERIFY(QTest::qWaitForWindowExposed(m_window));
        QCOMPARE(controller()->selected(), id);
        QVERIFY(controller()->isLocked());
        QVERIFY(submitUnlock(m_window, u"profile-reopen-test"_s));
        QVERIFY(waitFor([&] { return !controller()->isLocked() && view(); }));
        QCOMPARE(tabs()->rowCount(), 1);
    }

    void pictureChooserUsesTheController()
    {
        const ScopedQuickDialogs quickDialogs;
        const Window shown(m_window);
        QTRY_COMPARE(m_window->size(), QSize(1440, 900));
        QVERIFY(QTest::qWaitForWindowActive(m_window));
        shown.click(shown.button(u"Create a profile"_s));
        QQuickItem *choose = nullptr;
        QTRY_VERIFY(choose = shown.button(u"Choose a picture"_s));
        m_window->grabWindow();
        shown.click(choose);
        QObject *dialog = nullptr;
        QTRY_VERIFY(dialog = shown.object(u"profilePictureDialog"_s));
        const QPointer<QObject> firstDialog = dialog;
        QuickDialogSurface surface;
        QTRY_VERIFY((surface = QuickDialogSurface::find(m_window, "QQuickFileDialogImpl")).shown());
        const QString path = m_directory->filePath(u"picture.png"_s);
        QImage image(60, 60, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(path));
        QVERIFY(dialog->setProperty("selectedFile", QUrl::fromLocalFile(path)));
        QVERIFY(QMetaObject::invokeMethod(dialog, "accepted"));
        QTRY_VERIFY(controller()->newPicture() != ProfileListModel::defaultPicture());
        QTRY_VERIFY(!shown.object(u"profilePictureDialog"_s));
        QTRY_VERIFY(firstDialog.isNull());
        QTRY_VERIFY(surface.retired());

        const QUrl picture = controller()->newPicture();
        shown.click(choose);
        QTRY_VERIFY(dialog = shown.object(u"profilePictureDialog"_s));
        QVERIFY(firstDialog.isNull());
        QTRY_VERIFY((surface = QuickDialogSurface::find(m_window, "QQuickFileDialogImpl")).shown());
        QVERIFY(QMetaObject::invokeMethod(dialog, "reject"));
        QTRY_VERIFY(!shown.object(u"profilePictureDialog"_s));
        QTRY_VERIFY(surface.retired());
        QCOMPARE(controller()->newPicture(), picture);

        // Closing the owner also retires an unanswered picture chooser.
        shown.click(choose);
        QTRY_VERIFY(dialog = shown.object(u"profilePictureDialog"_s));
        const QPointer<QObject> retiringDialog = dialog;
        QTRY_VERIFY((surface = QuickDialogSurface::find(m_window, "QQuickFileDialogImpl")).shown());
        QVERIFY(!m_window->close());
        QTRY_VERIFY(m_window.isNull());
        QTRY_VERIFY(retiringDialog.isNull());
        QTRY_VERIFY(surface.retired());
    }

    void closingBeforeDispatchCancelsPendingCreation()
    {
        std::function<void()> work;
        controller()->setCreateDispatch([&](std::function<void()> next) {
            QVERIFY(!work);
            work = std::move(next);
        });
        QVERIFY(beginProfile(m_window, u"Volcano"_s, u"cancelled-profile-test"_s));
        QCOMPARE(controller()->createAttempt(), int(ProfilesController::CreateWorking));
        const QPointer<QQuickWindow> old = m_window;
        QVERIFY(!m_window->close());
        QTRY_VERIFY(old.isNull());
        QVERIFY(work);
        work();
        QTest::qWait(100);
        QVERIFY(sessions()->registry().profiles().isEmpty());
        openFirst();
        QVERIFY(m_window);
        QVERIFY(QTest::qWaitForWindowExposed(m_window));
        QVERIFY(Window(m_window).button(u"Create a profile"_s));
    }

    // A window that goes takes nothing from the one where a profile is being made.
    void anotherWindowCannotCancelCreation()
    {
        std::function<void()> work;
        controller()->setCreateDispatch([&](std::function<void()> next) {
            QVERIFY(!work);
            work = std::move(next);
        });
        QVERIFY(beginProfile(m_window, u"Volcano"_s, u"new-window-profile-test"_s));
        QVERIFY(work);
        // Only now: on Wayland, keys go to the newest window until the kid clicks another one.
        BrowserWindow *other = m_windows->openInitial();
        QVERIFY(other && QTest::qWaitForWindowExposed(other->window()));
        const QPointer<QQuickWindow> closing = other->window();
        closing->close();
        QTRY_VERIFY(closing.isNull());
        QCOMPARE(controller()->createAttempt(), int(ProfilesController::CreateWorking));
        work();
        QVERIFY(waitFor([&] { return controller()->hasProfiles() && !controller()->isLocked(); }));
    }

    // The kid looks at something else while the profile is made: it opens, but not in front.
    void createdProfileDoesNotJumpToTheFront()
    {
        QVERIFY(beginProfile(m_window, u"Volcano"_s, u"created-behind-test"_s));
        QVERIFY(Window(m_window).choosePlace(u"Guest"_s));
        QCOMPARE(m_opened->entries()->kind(), WindowEntries::Guest);
        QVERIFY(waitFor([&] { return controller()->hasProfiles(); }, profilePatience));
        QTRY_COMPARE(m_opened->entries()->rowCount(), 3);
        QTest::qWait(300);
        QCOMPARE(m_opened->entries()->kind(), WindowEntries::Guest);
        const QUuid id = sessions()->registry().profiles().first().id;
        QCOMPARE(sessions()->session(id)->state(), ProfileSession::State::Unlocked);
    }

    // From the welcome page into the same window.
    void firstStartLeadsToGuestAndNoProfile_data()
    {
        QTest::addColumn<QString>("button");
        QTest::addColumn<int>("kind");
        QTest::newRow("Guest") << u"Use Guest"_s << int(WindowEntries::Guest);
        QTest::newRow("No profile") << u"Use no profile"_s << int(WindowEntries::NoProfile);
    }
    void firstStartLeadsToGuestAndNoProfile()
    {
        QFETCH(QString, button);
        QFETCH(int, kind);
        const Window shown(m_window);
        shown.click(shown.button(button));
        QTRY_VERIFY(!shown.button(u"Create a profile"_s));
        QCOMPARE(int(m_opened->entries()->kind()), kind);
        QCOMPARE(m_windows->windows().size(), 1);
        QVERIFY(view() && view()->isEmpty());
        QTRY_VERIFY(m_window->activeFocusItem()
                    && m_window->activeFocusItem()->inherits("QQuickTextField"));
        QVERIFY(!controller()->hasProfiles());
        // The form is only one click away, and its cancel leads back here.
        shown.click(shown.itemWith("label", u"Add profile"_s));
        QTRY_COMPARE(passwordInputs(m_window).size(), 2);
        shown.click(shown.button(u"Cancel"_s));
        QTRY_VERIFY(passwordInputs(m_window).isEmpty());
        QVERIFY(!shown.button(u"Create a profile"_s));
        QCOMPARE(int(m_opened->entries()->kind()), kind);
    }

private:
    Engine &m_engine;
    std::unique_ptr<QTemporaryDir> m_directory;
    std::unique_ptr<BrowserWindows> m_windows;
    QPointer<BrowserWindow> m_opened;
    QPointer<QQuickWindow> m_window;
};

WAKABA_BROWSER_TEST_MAIN(TestProfileFlow)
#include "tst_profileflow.moc"
