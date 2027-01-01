// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "activitywatcher.h"

#include <QInputMethodEvent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestActivityWatcher : public QObject
{
    Q_OBJECT

private:
    QQuickWindow m_window;
    QQuickWindow m_other;
    int m_count = 0;
    ActivityWatcher m_watcher{&m_window, [this] { ++m_count; }};

private slots:
    void init() { m_count = 0; }

    void countsUse()
    {
        QTest::mouseMove(&m_window, {5, 5});
        QVERIFY(std::exchange(m_count, 0) > 0);
        QTest::mouseClick(&m_window, Qt::LeftButton, {}, {5, 5});
        QVERIFY(std::exchange(m_count, 0) > 0);
        QTest::keyClick(&m_window, Qt::Key_A);
        QVERIFY(std::exchange(m_count, 0) > 0);
        QTest::wheelEvent(&m_window, {5, 5}, {0, 120});
        QVERIFY(std::exchange(m_count, 0) > 0);
        // An input method writes to the control, past the window.
        QQuickItem control(m_window.contentItem());
        QInputMethodEvent composing(u"x"_s, {});
        QCoreApplication::sendEvent(&control, &composing);
        QCOMPARE(m_count, 1);
    }

    void ignoresTheRest()
    {
        QTest::keyClick(&m_other, Qt::Key_A);
        QTest::mouseClick(&m_other, Qt::LeftButton, {}, {5, 5});
        QEvent update(QEvent::UpdateRequest);
        QCoreApplication::sendEvent(&m_window, &update);
        QCOMPARE(m_count, 0);
    }
};

QTEST_MAIN(TestActivityWatcher)
#include "tst_activitywatcher.moc"
