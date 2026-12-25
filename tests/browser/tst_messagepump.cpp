// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "messagepump.h"

#include <QEventLoop>
#include <QTest>
#include <QThread>

#include <memory>

using namespace wakaba;
using namespace std::chrono_literals;

class TestMessagePump : public QObject
{
    Q_OBJECT

private slots:
    void sleepsUntilAsked()
    {
        int runs = 0;
        MessagePump pump([&] { ++runs; });
        QTest::qWait(100);
        QCOMPARE(runs, 0);
        pump.scheduleWork(0ms);
        QCOMPARE(runs, 0);
        QTRY_VERIFY(runs > 0);
    }

    void keepsRunning()
    {
        int runs = 0;
        MessagePump pump([&] { ++runs; });
        pump.scheduleWork(0ms);
        QTRY_VERIFY(runs >= 5);
    }

    void requestFromAnotherThread()
    {
        QThread *ranIn = nullptr;
        MessagePump pump([&] { ranIn = QThread::currentThread(); });
        const std::unique_ptr<QThread> thread(QThread::create([&] { pump.scheduleWork(0ms); }));
        thread->start();
        QVERIFY(thread->wait());
        QTRY_COMPARE(ranIn, QThread::currentThread());
    }

    void eventLoopInsideWork()
    {
        int depth = 0;
        int deepest = 0;
        int runs = 0;
        MessagePump *self = nullptr;
        MessagePump pump([&] {
            deepest = std::max(deepest, ++depth);
            if (++runs == 1) {
                self->scheduleWork(0ms);
                QEventLoop loop;
                QTimer::singleShot(100, &loop, &QEventLoop::quit);
                loop.exec();
            }
            --depth;
        });
        self = &pump;
        pump.scheduleWork(0ms);
        QTRY_VERIFY(runs >= 3);
        QCOMPARE(deepest, 1);
    }

    // The engine asks for more from inside its work all the time.
    void busyWorkLeavesTimeForOthers()
    {
        MessagePump *self = nullptr;
        MessagePump pump([&] { self->scheduleWork(0ms); });
        self = &pump;
        pump.scheduleWork(0ms);
        int ticks = 0;
        QTimer timer;
        connect(&timer, &QTimer::timeout, this, [&] { ++ticks; });
        timer.start(1);
        QTRY_VERIFY(ticks >= 10);
    }
};

QTEST_GUILESS_MAIN(TestMessagePump)
#include "tst_messagepump.moc"
