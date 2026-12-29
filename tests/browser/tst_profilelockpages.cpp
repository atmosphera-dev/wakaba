// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profilewindowfortests.h"

#include "alloyprofilebackend.h"
#include "browserwindows.h"
#include "profilewindows.h"

#include <QDir>
#include <QImage>
#include <QRegularExpression>
#include <QTemporaryDir>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

bool saveStableCapture(QQuickWindow *window, const QString &folder, const QSize &size)
{
    Browser(window).resize(size);
    QImage previous;
    QImage final;
    const bool stable = QTest::qWaitFor(
            [&] {
                const QImage now = window->grabWindow();
                const bool same = !previous.isNull() && now == previous && now.size() == size;
                previous = now;
                if (same)
                    final = now;
                return same;
            },
            patience);
    return stable
            && final.save(QDir(folder).filePath(
                    u"lock-%1x%2.png"_s.arg(size.width()).arg(size.height())));
}

} // namespace

class TestProfileLockPages : public QObject
{
    Q_OBJECT

public:
    explicit TestProfileLockPages(Engine &engine) : m_engine(engine) { }

private slots:
    void init()
    {
        QTest::failOnWarning(QRegularExpression(u".*TypeError.*"_s));
        QTest::failOnWarning(QRegularExpression(u".*No such signal.*"_s));
        m_directory = std::make_unique<QTemporaryDir>();
        QVERIFY(m_directory->isValid());
        openWindow();
        QVERIFY(m_window);
        QVERIFY(QTest::qWaitForWindowExposed(m_window));
        QVERIFY(beginProfile(m_window, u"Volcano"_s, u"lock-page-test"_s));
        QVERIFY(waitFor([&] {
            return m_windows->profiles()->hasProfiles()
                    && !m_windows->profiles()->controller()->isLocked();
        }));
    }

    void cleanup()
    {
        m_windows->profiles()->sessions()->lockAll(ProfileSession::LockReason::Sleep);
        QVERIFY(waitFor([&] { return m_windows->profiles()->sessions()->allLocked(); }));
        m_windows.reset();
        m_directory.reset();
        QTRY_VERIFY_WITH_TIMEOUT(pageProcesses().size() <= 1, patience);
    }

    void eachReasonKeepsTheRealLockedProfileScreen_data()
    {
        QTest::addColumn<int>("reason");
        QTest::addColumn<QString>("message");
        QTest::addColumn<bool>("loss");
        using Reason = ProfileSession::LockReason;
        QTest::newRow("startup") << int(Reason::None)
                                 << u"Every profile is locked when Wakaba starts"_s << false;
        QTest::newRow("kid") << int(Reason::Kid) << u"You locked it"_s << false;
        QTest::newRow("idle") << int(Reason::Idle) << u"Locked after 15 minutes without use"_s
                              << false;
        QTest::newRow("sleep") << int(Reason::Sleep) << u"Locked when the computer went to sleep"_s
                               << false;
        QTest::newRow("sleep-changes-lost")
                << int(Reason::Sleep) << u"Locked when the computer went to sleep"_s << true;
        QTest::newRow("screen") << int(Reason::ScreenLock) << u"Locked together with the screen"_s
                                << false;
        QTest::newRow("user-switch") << int(Reason::UserSwitch)
                                     << u"Locked when someone else used the computer"_s << false;
        QTest::newRow("closing") << int(Reason::Closing) << u"Locked when Wakaba was closed"_s
                                 << false;
        QTest::newRow("trouble") << int(Reason::Trouble)
                                 << u"Locked because Wakaba could not read or save this profile"_s
                                 << false;
        QTest::newRow("trouble-changes-lost")
                << int(Reason::Trouble)
                << u"Locked because Wakaba could not read or save this profile"_s << true;
    }

    void eachReasonKeepsTheRealLockedProfileScreen()
    {
        QFETCH(int, reason);
        QFETCH(QString, message);
        QFETCH(bool, loss);
        auto *profiles = m_windows->profiles();
        const QUuid id = profiles->controller()->selected();
        if (loss)
            emit m_engine.profiles()->changesLost(id);
        const auto lockReason = static_cast<ProfileSession::LockReason>(reason);
        // Inject the documented reason, not an OS sleep/screen-switch event.
        QVERIFY(profiles->sessions()->session(id)->lock(
                lockReason == ProfileSession::LockReason::None ? ProfileSession::LockReason::Closing
                                                               : lockReason));
        QVERIFY(waitFor([&] { return profiles->sessions()->allLocked(); }));
        if (lockReason == ProfileSession::LockReason::None) {
            m_windows.reset();
            openWindow();
            QVERIFY(m_window);
            QVERIFY(QTest::qWaitForWindowExposed(m_window));
            profiles = m_windows->profiles();
        }
        QCOMPARE(profiles->controller()->lockReason(), reason);
        QVERIFY(!m_window->property("view").value<PageView *>());
        QVERIFY(!m_engine.profiles()->context(id));
        QCOMPARE(m_window->title(), u"Wakaba"_s);
        QTRY_VERIFY(Window(m_window).itemWith("text", message));
        if (loss)
            QTRY_VERIFY(
                    Window(m_window).itemWith("text", u"The last changes could not be saved"_s));
        const QString output = qEnvironmentVariable("WAKABA_LOCK_REASONS_CAPTURE");
        if (!output.isEmpty()) {
            const QString folder =
                    QDir(output).filePath(QString::fromLatin1(QTest::currentDataTag()));
            QVERIFY(QDir().mkpath(folder));
            QVERIFY(saveStableCapture(m_window, folder, {1440, 900}));
            QVERIFY(saveStableCapture(m_window, folder, {900, 600}));
        }
    }

private:
    void openWindow()
    {
        m_windows = std::make_unique<BrowserWindows>(&m_engine, m_directory->path());
        m_window = m_windows->openProfiles();
        if (m_window)
            Browser(m_window).resize({1440, 900});
    }

    Engine &m_engine;
    std::unique_ptr<QTemporaryDir> m_directory;
    std::unique_ptr<BrowserWindows> m_windows;
    QPointer<QQuickWindow> m_window;
};

WAKABA_BROWSER_TEST_MAIN(TestProfileLockPages)
#include "tst_profilelockpages.moc"
