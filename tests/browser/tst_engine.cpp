// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "engine.h"
#include "platform.h"

#include <QGuiApplication>
#include <QSignalSpy>
#include <QTest>

using namespace wakaba;

class TestEngine : public QObject
{
    Q_OBJECT

public:
    TestEngine(int argc, char **argv) : m_argc(argc), m_argv(argv) { }

private:
    int m_argc;
    char **m_argv;

private slots:
    void stopWithoutStart()
    {
        Engine engine;
        engine.stop();
    }

    // Only possible once in a process.
    void startAndStop()
    {
        Engine engine;
        QSignalSpy initialized(&engine, &Engine::initialized);
        QVERIFY(engine.start(m_argc, m_argv));
        QTRY_COMPARE_WITH_TIMEOUT(initialized.size(), 1, 15000);
        engine.stop();
        engine.stop();
    }
};

int main(int argc, char **argv)
{
    if (const auto exitCode = Engine::runHelperProcess(argc, argv))
        return *exitCode;
    platform::prepareProcess();
    QGuiApplication app(argc, argv);
    TestEngine test(argc, argv);
    return QTest::qExec(&test, argc, argv);
}

#include "tst_engine.moc"
