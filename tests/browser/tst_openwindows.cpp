// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "openwindows.h"

#include <QCloseEvent>
#include <QPointer>
#include <QSignalSpy>
#include <QTest>
#include <QWindow>

using namespace wakaba;

namespace {

// Closes at once, or asks first.
class AskingWindow : public QWindow
{
    Q_OBJECT

public:
    explicit AskingWindow(bool asks = false) : m_asks(asks) { }

    int asked = 0;

    void agree()
    {
        m_asks = false;
        close();
    }

signals:
    void closingAsked();
    void stayed();

protected:
    void closeEvent(QCloseEvent *event) override
    {
        if (!m_asks)
            return;
        event->ignore();
        ++asked;
        emit closingAsked();
    }

private:
    bool m_asks;
};

// The same preparation protocol as BrowserWindow, without a page engine.
class PreparedWindow : public QWindow
{
    Q_OBJECT
public:
    int asked = 0;
    int resets = 0;
    bool prepared = false;

    Q_INVOKABLE void prepareClose()
    {
        ++asked;
        emit closingAsked();
    }
    void agree()
    {
        prepared = true;
        emit closeReady();
    }
    Q_INVOKABLE void resetClose()
    {
        ++resets;
        prepared = false;
    }
    Q_INVOKABLE void finishClose() { close(); }

signals:
    void closeReady();
    void closeRequested();
    void closingAsked();
    void stayed();
};

} // namespace

class TestOpenWindows : public QObject
{
    Q_OBJECT

private:
    static QPointer<AskingWindow> add(OpenWindows &windows, bool asks = false)
    {
        auto *window = new AskingWindow(asks);
        window->show();
        windows.add(window);
        return window;
    }

private slots:
    void ordinaryClosesShareTheQuestionOwner()
    {
        OpenWindows windows;
        QPointer<PreparedWindow> first = new PreparedWindow;
        QPointer<PreparedWindow> second = new PreparedWindow;
        first->show();
        second->show();
        windows.add(first);
        windows.add(second);
        emit first->closeRequested();
        QTRY_COMPARE(first->asked, 1);
        emit second->closeRequested();
        QCOMPARE(second->asked, 0);
        first->agree();
        QTRY_VERIFY(!first);
        QTRY_COMPARE(second->asked, 1);
        emit second->stayed();
        QVERIFY(second->isVisible());
        QVERIFY(!windows.isQuitting());
    }

    void quitAdoptsTheQuestionAlreadyShown()
    {
        OpenWindows windows;
        QPointer<PreparedWindow> first = new PreparedWindow;
        QPointer<PreparedWindow> second = new PreparedWindow;
        first->show();
        second->show();
        windows.add(first);
        windows.add(second);
        emit first->closeRequested();
        QTRY_COMPARE(first->asked, 1);
        windows.quit();
        QCOMPARE(first->asked, 1);
        QCOMPARE(second->asked, 0);
        first->agree();
        QTRY_COMPARE(second->asked, 1);
        QVERIFY(first && first->isVisible());
        emit second->stayed();
        QVERIFY(first->isVisible() && second->isVisible());
        QVERIFY(!first->prepared);
    }

    void allAgreementsBeforeAnyClosure()
    {
        OpenWindows windows;
        QSignalSpy closed(&windows, &OpenWindows::allClosed);
        QPointer<PreparedWindow> first = new PreparedWindow;
        QPointer<PreparedWindow> second = new PreparedWindow;
        first->show();
        second->show();
        windows.add(first);
        windows.add(second);
        windows.quit();
        QTRY_COMPARE(first->asked + second->asked, 1);
        const auto asking = first->asked ? first : second;
        const auto next = first->asked ? second : first;
        asking->agree();
        QTRY_COMPARE(next->asked, 1);
        QCOMPARE(windows.windows().size(), 2);
        QVERIFY(first->isVisible() && second->isVisible());
        emit next->stayed();
        QVERIFY(!windows.isQuitting());
        QVERIFY(!first->prepared && !second->prepared);
        QCOMPARE(first->resets, 1);
        QCOMPARE(second->resets, 1);
        QCOMPARE(closed.count(), 0);

        const int before = first->asked + second->asked;
        windows.quit();
        QTRY_COMPARE(first->asked + second->asked, before + 1);
        const auto again = first->asked > second->asked ? first : second;
        // Both have been asked once already; whichever was asked anew agrees first.
        again->agree();
        QTRY_COMPARE(first->asked + second->asked, before + 2);
        (again == first ? second : first)->agree();
        QTRY_COMPARE(closed.count(), 1);
        QTRY_VERIFY(!first && !second);
    }

    void nextToClose()
    {
        QWindow first;
        QWindow second;
        QWindow other;
        QCOMPARE(wakaba::nextToClose({}, &other), nullptr);
        QCOMPARE(wakaba::nextToClose({&first, &second}, &first), &first);
        QCOMPARE(wakaba::nextToClose({&first, &second}, &other), &second);
        QCOMPARE(wakaba::nextToClose({&first, &second}, nullptr), &second);
    }

    void bringForward()
    {
        QWindow window;
        window.setWindowStates(Qt::WindowMaximized | Qt::WindowMinimized);
        wakaba::bringForward(&window);
        QCOMPARE(window.windowStates(), Qt::WindowMaximized);
    }

    void closedOneByOne()
    {
        OpenWindows windows;
        QSignalSpy allClosed(&windows, &OpenWindows::allClosed);
        const auto first = add(windows);
        const auto second = add(windows);
        first->close();
        QTRY_VERIFY(!first);
        QVERIFY(second && second->isVisible());
        QCOMPARE(allClosed.size(), 0);
        second->close();
        QCOMPARE(allClosed.size(), 1);
        QTRY_VERIFY(!second);
    }

    void quit()
    {
        OpenWindows windows;
        QSignalSpy allClosed(&windows, &OpenWindows::allClosed);
        const QList<QPointer<AskingWindow>> open{add(windows), add(windows), add(windows)};
        windows.quit();
        QTRY_COMPARE(allClosed.size(), 1);
        for (const auto &window : open)
            QTRY_VERIFY(!window);
        QVERIFY(!windows.isQuitting());
    }

    // The next window isn't asked before the last one is gone.
    void oneQuestionAtATime()
    {
        OpenWindows windows;
        QSignalSpy allClosed(&windows, &OpenWindows::allClosed);
        const QList<QPointer<AskingWindow>> open{add(windows, true), add(windows, true)};
        const auto asked = [&] {
            QList<AskingWindow *> result;
            for (const auto &window : open) {
                if (window && window->isVisible() && window->asked > 0)
                    result << window;
            }
            return result;
        };
        windows.quit();
        QTest::qWait(50);
        QCOMPARE(asked().size(), 1);
        AskingWindow *first = asked().front();
        // Quitting again asks nothing new.
        windows.quit();
        QTest::qWait(50);
        QCOMPARE(asked(), QList{first});
        QCOMPARE(first->asked, 1);

        first->agree();
        QTRY_COMPARE(windows.windows().size(), 1);
        QTRY_COMPARE(asked().size(), 1);
        QCOMPARE(allClosed.size(), 0);
        asked().front()->agree();
        QTRY_COMPARE(allClosed.size(), 1);
    }

    void stayed()
    {
        OpenWindows windows;
        QSignalSpy allClosed(&windows, &OpenWindows::allClosed);
        const auto kept = add(windows);
        const auto asking = add(windows, true);
        const auto closed = add(windows);
        // The newest first, unless another one is used.
        QTRY_VERIFY(QGuiApplication::focusWindow() == closed);
        windows.quit();
        QTRY_VERIFY(!closed);
        QTRY_VERIFY(asking->asked == 1 || !kept);
        QVERIFY(windows.isQuitting());
        emit asking->stayed();
        QVERIFY(!windows.isQuitting());
        QTest::qWait(50);
        QVERIFY(asking->isVisible());
        const auto left = windows.windows().size();
        QVERIFY(left >= 1);

        // Closed later, it takes no other window with it.
        const auto another = add(windows);
        asking->agree();
        QTRY_VERIFY(!asking);
        QTest::qWait(50);
        QCOMPARE(windows.windows().size(), left);
        QVERIFY(another && another->isVisible());
        QCOMPARE(allClosed.size(), 0);

        // And quitting can begin anew.
        windows.quit();
        QTRY_COMPARE(allClosed.size(), 1);
    }

    // The user closes another window while one still asks.
    void anotherIsClosedMeanwhile()
    {
        OpenWindows windows;
        QSignalSpy allClosed(&windows, &OpenWindows::allClosed);
        const auto first = add(windows, true);
        const auto second = add(windows, true);
        windows.quit();
        QTRY_VERIFY(first->asked + second->asked == 1);
        const auto asking = first->asked ? first : second;
        const auto other = first->asked ? second : first;
        other->agree();
        QTRY_VERIFY(!other);
        QVERIFY(asking->isVisible());
        QCOMPARE(asking->asked, 1);
        asking->agree();
        QTRY_COMPARE(allClosed.size(), 1);
    }

    // The question has to be seen.
    void askingComesForward()
    {
        OpenWindows windows;
        const auto window = add(windows, true);
        window->showMinimized();
        windows.quit();
        QCOMPARE(window->asked, 1);
        QVERIFY(!(window->windowStates() & Qt::WindowMinimized));
    }

    void deletedWithTheList()
    {
        QPointer<AskingWindow> window;
        {
            OpenWindows windows;
            window = add(windows, true);
        }
        QVERIFY(!window);
    }
};

QTEST_MAIN(TestOpenWindows)
#include "tst_openwindows.moc"
