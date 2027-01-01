// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "secrettext.h"

#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestSecretText : public QObject
{
    Q_OBJECT

private slots:
    void typesAndRemoves();
    void movesAndSelects();
    void leavesOutControlCharacters();
    void countsLettersAndNotCharacters();
    void commitsReplacementRanges();
    void deletionOnlyReplacementPreservesInsertion_data();
    void deletionOnlyReplacementPreservesInsertion();
    void convertsLongGraphemeText();
    void givesItselfAway();
    void wipes();
    void overwritesOnlyItsOwn();
};

void TestSecretText::typesAndRemoves()
{
    SecretText text;
    text.insert(u"abd"_s);
    text.movePrevious(false);
    text.insert(u"c"_s);
    QCOMPARE(text.display(true), u"abcd"_s);
    QCOMPARE(text.cursor(), 3);
    text.removeBefore();
    text.removeAfter();
    QCOMPARE(text.display(true), u"ab"_s);
    text.removeAfter();
    QCOMPARE(text.display(true), u"ab"_s);
    text.moveToStart(false);
    text.removeBefore();
    QCOMPARE(text.display(true), u"ab"_s);
}

void TestSecretText::movesAndSelects()
{
    SecretText text;
    text.insert(u"abcd"_s);
    text.movePrevious(true);
    text.movePrevious(true);
    QCOMPARE(text.selectionStart(), 2);
    QCOMPARE(text.selectionEnd(), 4);
    // Moving on leaves the selection at its edge.
    text.movePrevious(false);
    QCOMPARE(text.cursor(), 2);
    QCOMPARE(text.selectionEnd(), 2);
    text.moveToEnd(true);
    text.insert(u"x"_s);
    QCOMPARE(text.display(true), u"abx"_s);
    text.selectAll();
    text.moveNext(false);
    QCOMPARE(text.cursor(), 3);
    text.selectAll();
    text.removeBefore();
    QVERIFY(text.isEmpty());
    text.moveTo(99, false);
    QCOMPARE(text.cursor(), 0);
}

void TestSecretText::leavesOutControlCharacters()
{
    SecretText text;
    text.insert(u"a b\n\tc\r\n\u2028\u2029"_s);
    QCOMPARE(text.display(true), u"a bc"_s);
}

void TestSecretText::countsLettersAndNotCharacters()
{
    SecretText text;
    // A cat face (two QChars), and an e with an accent of its own.
    text.insert(u"a\U0001F431e\u0301"_s);
    QCOMPARE(text.display(false), QString(3, QChar(0x2022)));
    QCOMPARE(text.toDisplay(5, false), 3);
    QCOMPARE(text.fromDisplay(2, false), 3);
    QCOMPARE(text.fromDisplay(9, false), 5);
    text.removeBefore();
    text.removeBefore();
    QCOMPARE(text.display(true), u"a"_s);
}

void TestSecretText::commitsReplacementRanges()
{
    SecretText text;
    text.insert(u"abcd"_s);
    text.commit(u"X"_s, -2, 1);
    QCOMPARE(text.display(true), u"abXd"_s);
    QCOMPARE(text.cursor(), 3);
    text.commit({}, -1, 1);
    QCOMPARE(text.display(true), u"abd"_s);
    text.selectAll();
    text.commit(u"new"_s, 0, 0);
    QCOMPARE(text.display(true), u"new"_s);
    text.commit(u"X"_s, -99, 99);
    QCOMPARE(text.display(true), u"X"_s);
}

void TestSecretText::deletionOnlyReplacementPreservesInsertion_data()
{
    QTest::addColumn<int>("start");
    QTest::addColumn<int>("length");
    QTest::addColumn<QString>("expected");
    QTest::addColumn<int>("cursor");
    QTest::newRow("before") << -3 << 1 << u"acdef"_s << 3;
    QTest::newRow("after") << 1 << 1 << u"abcde"_s << 4;
    QTest::newRow("across") << -1 << 2 << u"abcf"_s << 3;
    QTest::newRow("no deletion") << -2 << 0 << u"abcdef"_s << 4;
}

void TestSecretText::deletionOnlyReplacementPreservesInsertion()
{
    QFETCH(int, start);
    QFETCH(int, length);
    QFETCH(QString, expected);
    QFETCH(int, cursor);
    SecretText text;
    text.insert(u"abcdef"_s);
    text.moveTo(4, false);
    text.commit({}, start, length);
    QCOMPARE(text.display(true), expected);
    QCOMPARE(text.cursor(), cursor);
    text.insert(u"X"_s);
    QCOMPARE(text.display(true), expected.left(cursor) + u'X' + expected.sliced(cursor));
}

void TestSecretText::convertsLongGraphemeText()
{
    SecretText text;
    text.insert(QString(u"a\U0001F431e\u0301").repeated(1000));
    QCOMPARE(text.toDisplay(5000, false), 3000);
    QCOMPARE(text.fromDisplay(3000, false), 5000);
    QCOMPARE(text.toDisplay(9000, false), 3000);
    QCOMPARE(text.display(false).size(), 3000);
}

void TestSecretText::givesItselfAway()
{
    SecretText text;
    text.insert(u"abc"_s);
    QCOMPARE(text.take().text(), u"abc"_s);
    QVERIFY(text.isEmpty());
    QCOMPARE(text.cursor(), 0);
    QVERIFY(text.take().isEmpty());
}

void TestSecretText::wipes()
{
    SecretText text;
    text.insert(u"abc"_s);
    text.selectAll();
    text.wipe();
    QVERIFY(text.isEmpty());
    QCOMPARE(text.selectionEnd(), 0);
    text.insert(u"d"_s);
    QCOMPARE(text.display(true), u"d"_s);
}

void TestSecretText::overwritesOnlyItsOwn()
{
    QString text = u"abc"_s + u"def"_s;
    const QString shared = text;
    overwrite(text);
    QVERIFY(text.isEmpty());
    QCOMPARE(shared, u"abcdef"_s);
}

QTEST_APPLESS_MAIN(TestSecretText)
#include "tst_secrettext.moc"
