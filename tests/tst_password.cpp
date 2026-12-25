// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "password.h"

#include <QTest>

#include <algorithm>
#include <type_traits>
#include <utility>

using namespace wakaba;
using namespace Qt::StringLiterals;

static_assert(!std::is_copy_constructible_v<Password>);
static_assert(!std::is_copy_assignable_v<Password>);
static_assert(std::is_nothrow_move_constructible_v<Password>);

class TestPassword : public QObject
{
    Q_OBJECT

private:
    // A string that shares its memory with nobody.
    static QString typed() { return QString(u"correct horse"_s).append(u'!'); }

    static bool isZero(const QChar *text, qsizetype size)
    {
        return std::all_of(text, text + size, [](QChar unit) { return unit.isNull(); });
    }

private slots:
    void startsEmpty()
    {
        const Password password;
        QVERIFY(password.isEmpty());
        QVERIFY(password.text().isEmpty());
    }

    void takesTheTextOutOfTheString()
    {
        QString text = typed();
        QVERIFY(text.isDetached());
        const QChar *memory = text.constData();
        const qsizetype size = text.size();

        const Password password = Password::take(text);
        QCOMPARE(password.text(), typed());
        QVERIFY(text.isEmpty());
        // The string keeps its memory when it is made shorter.
        QCOMPARE(text.constData(), memory);
        QVERIFY(isZero(memory, size));
    }

    void leavesOtherStringsAlone()
    {
        QString text = typed();
        const QString shared = text;
        const Password password = Password::take(text);
        QCOMPARE(password.text(), typed());
        QVERIFY(text.isEmpty());
        QCOMPARE(shared, typed());
    }

    void takesNothing()
    {
        QString text;
        QVERIFY(Password::take(text).isEmpty());
    }

    void movingLeavesNothingBehind()
    {
        QString text = typed();
        Password first = Password::take(text);
        const QChar *memory = first.text().data();

        Password second = std::move(first);
        QVERIFY(first.isEmpty());
        QVERIFY(first.text().isEmpty());
        // The same memory, not a copy of it.
        QCOMPARE(second.text().data(), memory);

        Password third;
        third = std::move(second);
        QVERIFY(second.isEmpty());
        QCOMPARE(third.text(), typed());
    }

    void oneSpelling_data()
    {
        QTest::addColumn<QString>("a");
        QTest::addColumn<QString>("b");
        QTest::addColumn<bool>("same");
        QTest::newRow("latin") << u"caf\u00e9"_s << u"cafe\u0301"_s << true;
        QTest::newRow("cyrillic") << u"\u0439"_s << u"\u0438\u0306"_s << true;
        QTest::newRow("hangul") << u"\ud559"_s << u"\u1112\u1161\u11a8"_s << true;
        QTest::newRow("order of accents") << u"a\u0323\u0302"_s << u"a\u0302\u0323"_s << true;
        QTest::newRow("no accents") << u"correct horse!"_s << u"correct horse!"_s << true;
        QTest::newRow("only latin-1") << u"\u00e9\u00df"_s << u"\u00e9\u00df"_s << true;
        // What looks different is different.
        QTest::newRow("accent and none") << u"caf\u00e9"_s << u"cafe"_s << false;
        QTest::newRow("case") << u"\u00c9"_s << u"\u00e9"_s << false;
        QTest::newRow("ligature") << u"\ufb01x"_s << u"fix"_s << false;
    }

    void oneSpelling()
    {
        QFETCH(QString, a);
        QFETCH(QString, b);
        QFETCH(const bool, same);
        const Password first = inOneSpelling(Password::take(a));
        const Password second = inOneSpelling(Password::take(b));
        QVERIFY(!first.isEmpty());
        QCOMPARE(first.text() == second.text(), same);
        // Once is enough.
        QString again = first.text().toString();
        QCOMPARE(inOneSpelling(Password::take(again)).text(), first.text());
    }

    void oneSpellingOfNothing()
    {
        QVERIFY(inOneSpelling({}).isEmpty());
    }

    // The destructor and the assignment do the same.
    void wipingOverwrites()
    {
        QString text = typed();
        Password password = Password::take(text);
        const QChar *memory = password.text().data();
        const qsizetype size = password.text().size();
        password.wipe();
        QVERIFY(password.isEmpty());
        QVERIFY(isZero(memory, size));
        password.wipe();
        QVERIFY(password.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestPassword)
#include "tst_password.moc"
