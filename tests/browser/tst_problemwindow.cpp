// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "problemwindow.h"

#include <QAccessible>
#include <QQuickItem>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;
using Problem = ProblemWindow::Problem;

namespace {

QStringList texts(const QQuickItem *item)
{
    QStringList found;
    if (!item->isVisible())
        return found;
    if (const QString text = item->property("text").toString(); !text.isEmpty())
        found << text;
    for (const QQuickItem *child : item->childItems())
        found << texts(child);
    return found;
}

} // namespace

class TestProblemWindow : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QGuiApplication::setQuitOnLastWindowClosed(false); }
    void init() { QTest::failOnWarning(QRegularExpression(u".*"_s)); }

    void saysWhatIsWrong_data()
    {
        QTest::addColumn<int>("problem");
        QTest::addColumn<QString>("heading");
        QTest::addColumn<QString>("button");

        QTest::newRow("engine") << int(Problem::CannotStart) << u"Wakaba can't start"_s
                                << u"Close"_s;
        QTest::newRow("silent") << int(Problem::NoAnswer) << u"Wakaba doesn't answer"_s
                                << u"Stop waiting"_s;
        QTest::newRow("place") << int(Problem::UnknownPlace) << u"This profile is gone"_s
                               << u"Close"_s;
    }

    void saysWhatIsWrong()
    {
        QFETCH(int, problem);
        QFETCH(QString, heading);
        QFETCH(QString, button);
        const ProblemWindow shown{Problem(problem)};
        QVERIFY(shown.window());
        QVERIFY(QTest::qWaitForWindowExposed(shown.window()));
        const QStringList words = texts(shown.window()->contentItem());
        QVERIFY2(words.contains(heading), qPrintable(words.join(u'|')));
        QVERIFY2(words.contains(button), qPrintable(words.join(u'|')));

        // The keyboard is on the only thing to do.
        shown.window()->requestActivate();
        QTRY_VERIFY(shown.window()->activeFocusItem());
        QCOMPARE(shown.window()->activeFocusItem()->property("text"), button);
        QSignalSpy dismissed(&shown, &ProblemWindow::dismissed);
        QTest::keyClick(shown.window(), Qt::Key_Return);
        QTRY_COMPARE(dismissed.size(), 1);
    }

    void closingItIsAnAnswer()
    {
        const ProblemWindow shown(Problem::NoAnswer);
        QVERIFY(QTest::qWaitForWindowExposed(shown.window()));
        QSignalSpy dismissed(&shown, &ProblemWindow::dismissed);
        shown.window()->close();
        QCOMPARE(dismissed.size(), 1);
    }
};

QTEST_MAIN(TestProblemWindow)
#include "tst_problemwindow.moc"
