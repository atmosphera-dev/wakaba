// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "messagepump.h"

#include <QAbstractEventDispatcher>
#include <QEventLoop>
#include <QTest>
#include <QThread>

#include <unistd.h>

#include <memory>

using namespace wakaba;
using namespace std::chrono_literals;

namespace {

// Stands in for the connection that the engine's events arrive on.
class Pipe
{
public:
    Pipe()
    {
        if (pipe(m_ends) != 0)
            qFatal("No pipe");
    }
    ~Pipe()
    {
        close(m_ends[0]);
        close(m_ends[1]);
    }
    int reader() const { return m_ends[0]; }
    bool write() const { return ::write(m_ends[1], "x", 1) == 1; }
    bool read() const
    {
        char byte = 0;
        return ::read(m_ends[0], &byte, 1) == 1;
    }

private:
    int m_ends[2];
};

} // namespace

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

    // Nobody asked for work, so there is no timer that could have run it.
    void dataStartsWork()
    {
        const Pipe pipe;
        bool written = false;
        int runs = 0;
        MessagePump pump([&] {
            // Later runs come from the timer.
            if (++runs == 1)
                QVERIFY(written && pipe.read());
        });
        pump.watch(pipe.reader());
        QTest::qWait(100);
        QCOMPARE(runs, 0);
        written = pipe.write();
        QTRY_VERIFY(runs > 0);
    }

    void dataAfterWatching()
    {
        const Pipe pipe;
        int runs = 0;
        MessagePump pump([&] { ++runs; });
        pump.watch(pipe.reader());
        pump.stopWatching();
        QVERIFY(pipe.write());
        QTest::qWait(100);
        QCOMPARE(runs, 0);
    }

    // Data that arrives where the work can't read it yet must not keep Qt busy.
    void dataDuringEventLoopInsideWork()
    {
        const Pipe pipe;
        int depth = 0;
        int deepest = 0;
        int runs = 0;
        int rounds = 0;
        bool read = false;
        MessagePump pump([&] {
            deepest = std::max(deepest, ++depth);
            if (++runs == 1) {
                QVERIFY(pipe.write());
                QEventLoop loop;
                connect(QAbstractEventDispatcher::instance(), &QAbstractEventDispatcher::awake,
                        &loop, [&] { ++rounds; });
                QTimer::singleShot(200, &loop, &QEventLoop::quit);
                loop.exec();
            } else if (!read) {
                read = pipe.read();
            }
            --depth;
        });
        pump.watch(pipe.reader());
        pump.scheduleWork(0ms);
        QTRY_VERIFY(read);
        QCOMPARE(deepest, 1);
        // Without a pause it would be thousands.
        QVERIFY2(rounds < 100, qPrintable(QString::number(rounds)));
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
