// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "clipboardrules.h"

#include <QTest>

using namespace wakaba::clipboard;
using namespace Qt::StringLiterals;

Q_DECLARE_METATYPE(wakaba::clipboard::State)
Q_DECLARE_METATYPE(wakaba::clipboard::Step)

class TestClipboardRules : public QObject
{
    Q_OBJECT

private slots:
    void targetsForFormats()
    {
        const QStringList text{u"UTF8_STRING"_s, u"text/plain;charset=utf-8"_s, u"text/plain"_s};
        QCOMPARE(targetsFor({u"text/plain"_s}), text);
        QCOMPARE(targetsFor({u"UTF8_STRING"_s}), text);
        QCOMPARE(targetsFor({u"image/png"_s, u"text/html"_s, u"text/plain"_s}),
                 text + QStringList({u"text/html"_s, u"image/png"_s}));
        QCOMPARE(targetsFor({u"text/uri-list"_s, u"image/jpeg"_s}), QStringList());
        QCOMPARE(targetsFor({}), QStringList());
    }

    void kindsOfTargets()
    {
        QVERIFY(!kindOfTarget(u"TARGETS"_s));
        QVERIFY(!kindOfTarget(QString()));
        QVERIFY(!kindOfTarget(u"image/jpeg"_s));
        QCOMPARE(kindOfTarget(u"UTF8_STRING"_s)->format, u"text/plain"_s);
        QCOMPARE(kindOfTarget(u"text/html"_s)->format, u"text/html"_s);
        QCOMPARE(kindOfTarget(u"image/png"_s)->format, u"image/png"_s);
    }

    void steps_data()
    {
        QTest::addColumn<State>("state");
        QTest::addColumn<Step>("step");

        using enum Owner;
        using enum Content;
        QTest::newRow("no focus") << State{false, Nobody, FromElsewhere, true, true}
                                  << Step::Nothing;
        QTest::newRow("no focus, program's copy")
                << State{false, Program, FromElsewhere, true, true} << Step::Nothing;
        QTest::newRow("no focus, desktop")
                << State{false, Desktop, FromElsewhere, true, true} << Step::Nothing;
        QTest::newRow("no focus, own offer is old")
                << State{false, Bridge, FromElsewhere, true, true} << Step::Offer;
        QTest::newRow("no focus, page's copy is newer")
                << State{false, Page, FromElsewhere, false, true} << Step::Nothing;
        QTest::newRow("no focus, page's copy is older")
                << State{false, Page, FromElsewhere, true, true} << Step::AskOwner;

        QTest::newRow("first content")
                << State{true, Nobody, FromElsewhere, true, true} << Step::Offer;
        QTest::newRow("both empty")
                << State{true, Nobody, Content::Nothing, true, true} << Step::Nothing;

        QTest::newRow("own offer is current")
                << State{true, Bridge, FromElsewhere, false, true} << Step::Nothing;
        QTest::newRow("own offer is old")
                << State{true, Bridge, FromElsewhere, true, true} << Step::Offer;
        QTest::newRow("own offer was emptied")
                << State{true, Bridge, Content::Nothing, true, true} << Step::Offer;

        QTest::newRow("page's copy arrived")
                << State{true, Page, FromPage, false, true} << Step::Nothing;
        QTest::newRow("page's copy is newer")
                << State{true, Page, FromElsewhere, false, true} << Step::Nothing;
        QTest::newRow("page's copy is older")
                << State{true, Page, FromElsewhere, true, true} << Step::AskOwner;
        QTest::newRow("emptied after page's copy")
                << State{true, Page, Content::Nothing, true, true} << Step::Offer;
        QTest::newRow("empty before page's new copy")
                << State{true, Page, Content::Nothing, false, true} << Step::Nothing;
        QTest::newRow("emptied after page's copy, without focus")
                << State{false, Page, Content::Nothing, true, true} << Step::Offer;

        QTest::newRow("program's copy is newer")
                << State{true, Program, FromElsewhere, false, true} << Step::Nothing;
        QTest::newRow("program's copy is older")
                << State{true, Program, FromElsewhere, true, true} << Step::AskOwner;
        QTest::newRow("program copied after page")
                << State{true, Program, FromPage, false, true} << Step::Nothing;

        QTest::newRow("desktop that falls behind")
                << State{true, Desktop, FromElsewhere, false, true} << Step::Offer;
        QTest::newRow("desktop took page's copy")
                << State{true, Desktop, FromPage, false, true} << Step::Offer;
        QTest::newRow("desktop that keeps up")
                << State{true, Desktop, FromElsewhere, true, false} << Step::AskOwner;
        QTest::newRow("desktop, emptied")
                << State{true, Desktop, Content::Nothing, true, true} << Step::Nothing;
    }

    void steps()
    {
        QFETCH(State, state);
        QTEST(nextStep(state), "step");
    }

    void passedOnBySatellite()
    {
        const QStringList firefox{u"TIMESTAMP"_s,   u"TARGETS"_s,     u"MULTIPLE"_s,
                                  u"text/html"_s,   u"UTF8_STRING"_s, u"text/plain;charset=utf-8"_s,
                                  u"SAVE_TARGETS"_s};
        QVERIFY(isPassedOn(firefox,
                           {u"TIMESTAMP"_s, u"text/html"_s, u"UTF8_STRING"_s, u"text/plain"_s},
                           false));
        QVERIFY(isPassedOn({u"TARGETS"_s, u"UTF8_STRING"_s}, {u"UTF8_STRING"_s}, false));
        // From a Wayland program.
        QVERIFY(!isPassedOn(firefox, {u"text/html"_s, u"text/plain"_s}, false));
        QVERIFY(!isPassedOn({u"TARGETS"_s, u"UTF8_STRING"_s},
                            {u"text/plain"_s, u"TEXT"_s, u"STRING"_s, u"UTF8_STRING"_s}, false));
        QVERIFY(!isPassedOn({u"TARGETS"_s}, {}, false));

        // It only looks at the first twenty.
        QStringList many;
        for (int i = 0; i < 30; ++i)
            many << u"image/x-%1"_s.arg(i);
        QVERIFY(isPassedOn(many, many.first(20), false));
        QVERIFY(!isPassedOn(many, many, false));
    }

    void passedOnByCompositor()
    {
        const QStringList targets{u"TIMESTAMP"_s, u"TARGETS"_s, u"UTF8_STRING"_s, u"TEXT"_s,
                                  u"text/html"_s};
        QVERIFY(isPassedOn(targets, {u"text/plain"_s, u"text/html"_s}, true));
        QVERIFY(!isPassedOn(targets, {u"text/plain"_s}, true));
        QVERIFY(!isPassedOn(targets, {u"text/plain"_s, u"text/html"_s}, false));
    }

    void answers()
    {
        const QStringList targets{u"TARGETS"_s, u"UTF8_STRING"_s};
        const QStringList same{u"UTF8_STRING"_s};
        const QStringList other{u"text/plain"_s};
        QVERIFY(offersAfterAnswer(Owner::Desktop, nullptr, other, true));
        QVERIFY(!offersAfterAnswer(Owner::Desktop, &targets, other, true));
        QVERIFY(offersAfterAnswer(Owner::Program, nullptr, same, false));
        QVERIFY(offersAfterAnswer(Owner::Program, &targets, other, false));
        QVERIFY(!offersAfterAnswer(Owner::Program, &targets, same, false));
        QVERIFY(!offersAfterAnswer(Owner::Page, &targets, same, false));
    }
};

QTEST_GUILESS_MAIN(TestClipboardRules)
#include "tst_clipboardrules.moc"
