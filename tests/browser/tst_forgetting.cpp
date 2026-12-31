// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

// What QML keeps when places end. Whether anything of a real page stays is in tst_windows and
// test_profileflow_memory.py.

#include "forgetting.h"

#include "fakeprogram.h"

#include <QQmlEngine>
#include <QSignalSpy>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;
using LockReason = ProfileSession::LockReason;

namespace {

// Something that only QML has, and that nothing there uses any more.
class Kept : public QObject
{
};

} // namespace

class TestForgetting : public QObject
{
    Q_OBJECT

private slots:
    void clearsAwayWhenAPlaceEnds_data()
    {
        QTest::addColumn<QString>("how");
        for (const auto how : {"locked", "closed", "Guest closed", "window closed"})
            QTest::newRow(how) << QString::fromLatin1(how);
    }
    void clearsAwayWhenAPlaceEnds()
    {
        QFETCH(QString, how);
        FakeProgram p;
        QQmlEngine engine;
        Forgetting forgetting(p.entries, engine);
        QSignalSpy forgotten(&forgetting, &Forgetting::forgotten);
        const QUuid home = p.add(u"home"_s);
        WindowEntries other(p.entries);
        auto window = std::make_unique<WindowEntries>(p.entries);
        QVERIFY(p.unlock(*window, home));
        if (how == u"Guest closed")
            window->selectGuest();
        QPointer<Kept> kept = new Kept;
        engine.newQObject(kept);
        // Opening and choosing places is no reason.
        QTest::qWait(20);
        QCOMPARE(forgotten.size(), 0);
        QVERIFY(kept);

        if (how == u"locked")
            p.sessions.session(home)->lock(LockReason::ScreenLock);
        else if (how == u"window closed")
            window.reset();
        else
            p.entries.end({window->selectedEntry()}, OpenEntries::End::Closed);
        QTRY_VERIFY(!forgotten.isEmpty());
        QVERIFY(!kept);
    }

    // What shows a place is often deleted later. What it held has to go as well.
    void deletesFirstWhatIsToBeDeleted()
    {
        FakeProgram p;
        QQmlEngine engine;
        Forgetting forgetting(p.entries, engine);
        QSignalSpy forgotten(&forgetting, &Forgetting::forgotten);
        QPointer<Kept> kept = new Kept;
        QPointer<QObject> holder = new QObject;
        holder->setProperty("kept", QVariant::fromValue(engine.newQObject(kept)));
        forgetting.forget();
        QTRY_COMPARE(forgotten.size(), 1);
        QVERIFY(kept && holder);
        holder->deleteLater();
        forgetting.forget();
        QTRY_COMPARE(forgotten.size(), 2);
        QVERIFY(!holder && !kept);
    }

    // QML may be in the middle of clearing away just then, or have done it a moment ago.
    void clearsAwayWhateverQmlIsDoing_data()
    {
        QTest::addColumn<int>("much");
        QTest::addColumn<bool>("before");
        for (const int much : {0, 20, 40, 80, 160}) {
            QTest::addRow("%d thousand things in use", much) << much << false;
            QTest::addRow("%d thousand, and a moment ago", much) << much << true;
        }
    }
    void clearsAwayWhateverQmlIsDoing()
    {
        QFETCH(int, much);
        QFETCH(bool, before);
        FakeProgram p;
        QQmlEngine engine;
        Forgetting forgetting(p.entries, engine);
        QSignalSpy forgotten(&forgetting, &Forgetting::forgotten);
        QPointer<Kept> kept = new Kept;
        QJSValue held = engine.newQObject(kept);
        engine.evaluate(
                u"const all = [];"
                "function more() { for (let i = 0; i < 1000; ++i) all.push({ a: ['x' + i] }) }"_s);
        for (int i = 0; i < much; ++i) {
            engine.evaluate(u"more()"_s);
            if (i % 4 == 0)
                QCoreApplication::processEvents();
        }
        if (before)
            engine.collectGarbage();
        QVERIFY(kept);
        held = QJSValue();
        forgetting.forget();
        QTRY_COMPARE(forgotten.size(), 1);
        QVERIFY(!kept);
    }

    // What ends while it is still busy with something else.
    void startsOver()
    {
        FakeProgram p;
        QQmlEngine engine;
        Forgetting forgetting(p.entries, engine);
        QSignalSpy forgotten(&forgetting, &Forgetting::forgotten);
        QPointer<Kept> kept = new Kept;
        QJSValue held = engine.newQObject(kept);
        forgetting.forget();
        QCoreApplication::processEvents();
        held = QJSValue();
        forgetting.forget();
        QTRY_VERIFY(!forgotten.isEmpty());
        QVERIFY(!kept);
    }

    // It takes a moment, so places that end together are one reason.
    void placesThatEndTogether()
    {
        FakeProgram p;
        QQmlEngine engine;
        Forgetting forgetting(p.entries, engine);
        QSignalSpy forgotten(&forgetting, &Forgetting::forgotten);
        const QUuid home = p.add(u"home"_s);
        WindowEntries first(p.entries);
        WindowEntries second(p.entries);
        QVERIFY(p.unlock(first, home));
        second.selectAs(first);
        first.selectGuest();
        QVERIFY(first.selectedEntry() && second.selectedEntry());
        p.entries.end({first.selectedEntry(), second.selectedEntry()}, OpenEntries::End::Closed);
        QTRY_COMPARE(forgotten.size(), 1);
        QTest::qWait(20);
        QCOMPARE(forgotten.size(), 1);
    }
};

QTEST_GUILESS_MAIN(TestForgetting)

#include "tst_forgetting.moc"
