// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "editsteps.h"

#include <QHash>
#include <QSet>
#include <QSignalSpy>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestEditSteps : public QObject
{
    Q_OBJECT

private:
    // Places with values that are changed together with their steps.
    struct Page
    {
        void change(int element, const QString &place, const QString &value)
        {
            const QString before = values.value({element, place});
            values[{element, place}] = value;
            steps.changed(element, place, before, value,
                          [=, this](const QString &old) { values[{element, place}] = old; });
        }
        QString value(int element, const QString &place) const
        {
            return values.value({element, place});
        }

        QHash<std::pair<int, QString>, QString> values;
        QSet<int> gone;
        EditSteps steps{[this](int element) { return !gone.contains(element); }};
    };

private slots:
    void typingIsOneStep()
    {
        Page page;
        QSignalSpy can(&page.steps, &EditSteps::canUndoChanged);
        QVERIFY(!page.steps.canUndo());
        page.change(1, u"text"_s, u"L"_s);
        page.change(1, u"text"_s, u"La"_s);
        page.steps.endStep();
        page.change(1, u"text"_s, u"Lava"_s);
        QVERIFY(page.steps.canUndo());
        page.steps.undo();
        QCOMPARE(page.value(1, u"text"_s), u"La"_s);
        page.steps.undo();
        QVERIFY(page.value(1, u"text"_s).isNull());
        QVERIFY(!page.steps.canUndo());
        QCOMPARE(can.count(), 2);
        page.steps.undo();
    }

    void otherPlacesAreOtherSteps()
    {
        Page page;
        page.change(1, u"text"_s, u"a"_s);
        page.change(1, u"href"_s, u"b"_s);
        page.change(2, u"href"_s, u"c"_s);
        page.change(1, u"href"_s, u"d"_s);
        page.steps.undo();
        QCOMPARE(page.value(1, u"href"_s), u"b"_s);
        page.steps.undo();
        QVERIFY(page.value(2, u"href"_s).isNull());
        page.steps.undo();
        page.steps.undo();
        QVERIFY(page.value(1, u"href"_s).isNull());
        QVERIFY(!page.steps.canUndo());
    }

    // As when a drag ends where it began, or a letter is typed and deleted.
    void backToTheStartIsNoStep()
    {
        Page page;
        page.change(1, u"text"_s, u"a"_s);
        page.steps.endStep();
        page.change(1, u"text"_s, u"ab"_s);
        page.change(1, u"text"_s, u"a"_s);
        page.steps.undo();
        QVERIFY(page.value(1, u"text"_s).isNull());
        QVERIFY(!page.steps.canUndo());
    }

    // Nothing is a value too, and not what the page itself had.
    void emptyIsAValue()
    {
        Page page;
        page.change(1, u"alt"_s, u""_s);
        QVERIFY(page.steps.canUndo());
        page.steps.undo();
        QVERIFY(page.value(1, u"alt"_s).isNull());
    }

    void elementsThatAreGone()
    {
        Page page;
        page.change(1, u"text"_s, u"a"_s);
        page.change(2, u"text"_s, u"b"_s);
        page.gone = {2};
        page.steps.undo();
        QCOMPARE(page.value(2, u"text"_s), u"b"_s);
        QVERIFY(page.value(1, u"text"_s).isNull());

        page.change(1, u"text"_s, u"a"_s);
        QSignalSpy can(&page.steps, &EditSteps::canUndoChanged);
        page.gone = {1, 2};
        page.steps.lookAgain();
        QVERIFY(!page.steps.canUndo());
        QCOMPARE(can.count(), 1);
    }

    void newPage()
    {
        Page page;
        page.change(1, u"text"_s, u"a"_s);
        page.steps.clear();
        QVERIFY(!page.steps.canUndo());
        page.steps.undo();
        QCOMPARE(page.value(1, u"text"_s), u"a"_s);
    }
};

QTEST_GUILESS_MAIN(TestEditSteps)

#include "tst_editsteps.moc"
