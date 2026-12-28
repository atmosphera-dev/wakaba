// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// The source under two fingers. The events are made up here the way Wayland and Qt send them;
// how it feels only shows on a real touchpad.

#include "WaylandHoldAdapter.h"
#include "fakesourcemodel.h"
#include "rowview.h"
#include "wheelsteps.h"

#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QSignalSpy>
#include <QTest>
#include <QWheelEvent>
#include <QtQml/qqmlextensionplugin.h>

#include <chrono>
#include <cmath>
#include <memory>

Q_IMPORT_QML_PLUGIN(Wakaba_UiPlugin)

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

// The clock of the events.
quint64 now()
{
    using namespace std::chrono;
    return quint64(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

} // namespace

class TestTouchpad : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<FakeSourceModel> m_model;
    std::unique_ptr<QQuickView> m_window;
    QQuickItem *m_source = nullptr;
    QQuickItem *m_list = nullptr;
    RowView *m_rows = nullptr;

    void send(Qt::ScrollPhase phase, double fingers = 0, double across = 0)
    {
        // Wayland's distance as Qt passes it on.
        const QPoint angle(qRound(across * 12), qRound(fingers * 12));
        QWheelEvent event({100, 200}, m_window->mapToGlobal(QPointF(100, 200)),
                          QPoint(qRound(across), qRound(fingers)), angle, Qt::NoButton,
                          Qt::NoModifier, phase, false);
        event.setTimestamp(now());
        QCoreApplication::sendEvent(m_window.get(), &event);
    }
    // Qt sends the start and the end twice.
    void start()
    {
        send(Qt::ScrollBegin);
        send(Qt::ScrollBegin);
    }
    void lift()
    {
        send(Qt::ScrollEnd);
        send(Qt::ScrollEnd);
    }
    // Quickly up, so that the lines go on.
    void flick(double step = -8)
    {
        start();
        for (int i = 0; i < 8; ++i) {
            QTest::qWait(8);
            send(Qt::ScrollUpdate, step);
        }
        lift();
    }
    double y() const { return m_list->property("contentY").toDouble(); }
    bool isMoving() const { return m_source->property("scrolled").toBool(); }
    double placeOf(int nodeId) const { return m_rows->rowTop(m_model->firstRow(nodeId)) - y(); }

public slots:
    void note() { m_noted = std::round(y()); }

private:
    double m_noted = 0;

private slots:
    void init()
    {
        m_model = std::make_unique<FakeSourceModel>();
        m_model->setPage(u"volcanoes"_s);
        m_model->addLines(4000);
        m_window = std::make_unique<QQuickView>();
        m_window->setInitialProperties({{u"width"_s, 600}, {u"height"_s, 500}});
        m_window->loadFromModule("Wakaba.Ui", "SourceView");
        m_source = m_window->rootObject();
        QVERIFY(m_source);
        m_source->setProperty("model", QVariant::fromValue(m_model.get()));
        m_window->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_window.get()));
        m_list = m_source->findChild<QQuickItem *>(u"sourceLines"_s);
        m_rows = m_source->findChild<RowView *>();
        QVERIFY(m_list && m_rows);
        m_list->setProperty("contentY", 20000);
        QTest::mouseMove(m_window.get(), {100, 200});
        QTest::qWait(20);
    }
    void cleanup()
    {
        if (m_rows)
            QCOMPARE(m_rows->corrections(), 0);
        m_rows = nullptr;
        m_window.reset();
        m_model.reset();
    }

    void fingersMoveTheLines()
    {
        start();
        send(Qt::ScrollUpdate, -10);
        QCOMPARE(y(), 20040);
        QVERIFY(isMoving());
        send(Qt::ScrollUpdate, -2.5);
        QCOMPARE(y(), 20050);
        send(Qt::ScrollUpdate, 5);
        QCOMPARE(y(), 20030);
        // Lifted after a rest, they stay.
        QTest::qWait(150);
        lift();
        QVERIFY(!isMoving());
        QCOMPARE(y(), 20030);
    }

    void tinyContactTakesOverTheWheel()
    {
        auto *wheel = m_source->findChild<WheelSteps *>();
        QVERIFY(wheel);
        QTest::wheelEvent(m_window.get(), QPointF(100, 200), {0, -120});
        QVERIFY(wheel->isMoving());
        start();
        send(Qt::ScrollUpdate, -1.0 / 12);
        QVERIFY(!wheel->isMoving());
        send(Qt::ScrollUpdate, -10);
        QCOMPARE(y(), 20040);
        lift();
    }

    void linesGoOnAfterAFlick()
    {
        QSignalSpy pointed(m_source, SIGNAL(pointed(int,bool)));
        QSignalSpy touched(m_source, SIGNAL(touched()));
        flick();
        const double lifted = y();
        QCOMPARE(lifted, 20000 + 8 * 32);
        QVERIFY(isMoving());
        QTRY_VERIFY(y() > lifted + 100);
        QTRY_VERIFY(!isMoving());
        QCOMPARE(pointed.count(), 0);
        QVERIFY(touched.count() > 0);
    }

    void linesGoOnWhileThePageChanges()
    {
        flick();
        QTRY_VERIFY(y() > 20300);
        const int watched = m_model->data(m_model->index(m_rows->rowAt(y() + 250), 0),
                                          FakeSourceModel::NodeIdRole)
                                    .toInt();
        for (int i = 0; i < 5; ++i) {
            QVERIFY(isMoving());
            const double before = placeOf(watched);
            const double offset = y();
            m_model->addLines(10 + i);
            m_rows->settle();
            // Nothing jumped, and nothing was stopped.
            QCOMPARE(y(), offset);
            QCOMPARE(placeOf(watched), before);
            QVERIFY(isMoving());
            QTest::qWait(30);
            QVERIFY(y() > offset);
        }
    }

    void restingFingersStopIt()
    {
        auto *hold = InterActive::WaylandHoldAdapter::instance();
        flick();
        const double lifted = y();
        QTRY_VERIFY(y() > lifted);
        emit hold->holdBegan(quint32(now()), 2);
        QTRY_VERIFY(!isMoving());
        emit hold->holdEnded(quint32(now()), false);
        const double stopped = y();
        QTest::qWait(100);
        QCOMPARE(y(), stopped);
    }

    // Lifted in between, the lines go on.
    void aShortTouchDoesNot()
    {
        auto *hold = InterActive::WaylandHoldAdapter::instance();
        flick();
        emit hold->holdBegan(quint32(now()), 2);
        QTest::qWait(30);
        emit hold->holdEnded(quint32(now()), false);
        const double lifted = y();
        QTest::qWait(250);
        QVERIFY(isMoving());
        QVERIFY(y() > lifted);
    }

    void othersStopIt_data()
    {
        QTest::addColumn<int>("way");
        QTest::newRow("a step of the wheel") << 0;
        QTest::newRow("a key") << 1;
        QTest::newRow("the page is followed") << 2;
    }

    void othersStopIt()
    {
        QFETCH(int, way);
        flick();
        QVERIFY(isMoving());
        double place = -1;
        if (way == 0) {
            // From wherever the lines are when it comes.
            connect(m_source, SIGNAL(touched()), this, SLOT(note()));
            QTest::wheelEvent(m_window.get(), QPointF(100, 200), {0, -120});
            place = m_noted + 48;
        } else if (way == 1) {
            QTest::keyClick(m_window.get(), Qt::Key_Shift);
        } else {
            QMetaObject::invokeMethod(m_source, "follow", 200, 0.5);
            place = y();
        }
        QTRY_VERIFY(!isMoving());
        if (place >= 0)
            QCOMPARE(y(), place);
    }

    void theEndSpringsBack()
    {
        const double top = m_list->property("beginning").toDouble();
        m_list->setProperty("contentY", top);
        start();
        for (int i = 0; i < 12; ++i)
            send(Qt::ScrollUpdate, 20);
        // The place is the first one; only the picture goes further, and the highlight with it.
        QCOMPARE(y(), top);
        m_source->setProperty("pointedNode", 1);
        const auto highlight = [&] { return m_source->property("matchBox").toRectF().top(); };
        m_rows->settle();
        const QPointF line = m_rows->itemAt(0)->mapToItem(m_source, QPointF());
        QVERIFY(line.y() > 15);
        QCOMPARE(highlight(), line.y());
        lift();
        QTRY_VERIFY(!isMoving());
        QCOMPARE(y(), top);
        QCOMPARE(highlight(), 14);
    }

    void acrossIsNotForHere()
    {
        start();
        send(Qt::ScrollUpdate, -1, -10);
        send(Qt::ScrollUpdate, -1, -10);
        lift();
        QTRY_VERIFY(!isMoving());
        QCOMPARE(y(), 20000);
    }
};

int main(int argc, char **argv)
{
    // Otherwise it does nothing without a Wayland desktop.
    qputenv("IA_SCROLL_FORCE_ENABLE", "1");
    QGuiApplication app(argc, argv);
    TestTouchpad test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_touchpad.moc"
