// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "frameaction.h"

#include <QCoreApplication>
#include <QEvent>
#include <QImage>
#include <QPointer>
#include <QQuickWindow>
#include <QTest>

#include <memory>

using namespace wakaba;

class TestFrameAction : public QObject
{
    Q_OBJECT

private slots:
    void waitsForNewSynchronizationAndFrameEnd()
    {
        QQuickWindow window;
        int calls = 0;
        new FrameAction(&window, [&] { ++calls; });
        // An old frame, already synchronized before the new state was set.
        window.afterFrameEnd();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
        QCOMPARE(calls, 0);
        window.afterSynchronizing();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
        QCOMPARE(calls, 0);
        window.afterFrameEnd();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
        QCOMPARE(calls, 1);
        window.afterFrameEnd();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
        QCOMPARE(calls, 1);
    }

    void windowDestructionReleasesPendingWork()
    {
        bool called = false;
        std::weak_ptr<int> kept;
        {
            QQuickWindow window;
            auto capture = std::make_shared<int>(1);
            kept = capture;
            new FrameAction(&window, [capture, &called] { called = true; });
            window.afterSynchronizing();
            window.afterFrameEnd();
            // Even already queued notifications are cancelled with the receiver.
        }
        QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
        QVERIFY(!called);
        QVERIFY(kept.expired());
    }

    void realFrameContainsPublishedState()
    {
        QQuickWindow window;
        window.resize(160, 120);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        const QColor creating(0x14, 0x65, 0x43);
        window.setColor(creating);
        QImage submitted;
        new FrameAction(&window, [&] { submitted = window.grabWindow(); });
        QTRY_VERIFY(!submitted.isNull());
        QCOMPARE(submitted.pixelColor(80, 60), creating);
    }
};

QTEST_MAIN(TestFrameAction)
#include "tst_frameaction.moc"
