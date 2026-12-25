// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "profilehandle.h"

#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestProfileHandle : public QObject
{
    Q_OBJECT

private slots:
    void accepts_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("handle");

        const auto same = [](const char *name, const QString &text) {
            QTest::newRow(name) << text << text;
        };
        same("latin", u"school"_s);
        same("one letter", u"a"_s);
        same("space inside", u"my school"_s);
        same("digits and signs", u"#1 (2)"_s);
        same("cyrillic", u"школа"_s);
        same("greek", u"σχολείο"_s);
        same("hebrew", u"בית ספר"_s);
        same("arabic", u"مدرسة"_s);
        same("persian with a joiner", u"می\u200cخواهم"_s);
        same("hindi", u"विद्यालय"_s);
        same("chinese", u"学校"_s);
        same("japanese", u"がっこう"_s);
        same("korean", u"학교"_s);
        same("emoji", u"🦊"_s);
        same("joined emoji", u"👩\u200d🚀"_s);
        same("path", u"../school"_s);
        same("32 letters", QString(32, u'a'));
        same("32 letters of two units each", u"🦊"_s.repeated(32));
        QTest::newRow("space around") << u" \t school\n"_s << u"school"_s;
        QTest::newRow("wide space around") << u"\u3000学校\u00a0"_s << u"学校"_s;
        QTest::newRow("32 letters and space") << u"  "_s + QString(32, u'a') << QString(32, u'a');
        QTest::newRow("decomposed") << u"e\u0301cole"_s << u"\u00e9cole"_s;
    }

    void accepts()
    {
        QFETCH(QString, text);
        QFETCH(QString, handle);
        HandleProblem problem = HandleProblem::Taken;
        const std::optional<QString> clean = cleanHandle(text, &problem);
        QVERIFY(clean);
        QCOMPARE(problem, HandleProblem::None);
        QCOMPARE(*clean, handle);
        QVERIFY(cleanHandle(*clean) == clean);
    }

    void refuses_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<HandleProblem>("problem");
        QTest::newRow("empty") << QString() << HandleProblem::Empty;
        QTest::newRow("space") << u" \t\n\u3000"_s << HandleProblem::Empty;
        QTest::newRow("33 letters") << QString(33, u'a') << HandleProblem::TooLong;
        QTest::newRow("33 letters of two units each") << u"🦊"_s.repeated(33) << HandleProblem::TooLong;
        QTest::newRow("line break") << u"a\nb"_s << HandleProblem::Unusable;
        QTest::newRow("carriage return") << u"a\rb"_s << HandleProblem::Unusable;
        QTest::newRow("tab") << u"a\tb"_s << HandleProblem::Unusable;
        QTest::newRow("null") << u"a"_s + QChar(0) + u"b"_s << HandleProblem::Unusable;
        QTest::newRow("escape") << u"a\u001bb"_s << HandleProblem::Unusable;
        QTest::newRow("next line") << u"a\u0085b"_s << HandleProblem::Unusable;
        QTest::newRow("line separator") << u"a\u2028b"_s << HandleProblem::Unusable;
        QTest::newRow("paragraph separator") << u"a\u2029b"_s << HandleProblem::Unusable;
        QTest::newRow("right-to-left override") << u"a\u202eb"_s << HandleProblem::Unusable;
        QTest::newRow("isolate") << u"a\u2066b"_s << HandleProblem::Unusable;
        QTest::newRow("only invisible characters") << u"\u200b\u200d"_s << HandleProblem::Empty;
        QTest::newRow("only an accent") << u"\u0301"_s << HandleProblem::Empty;
        QTest::newRow("long and unusable") << QString(40, u'\t') + QString(40, u'a') + u"\tb"_s
                                           << HandleProblem::Unusable;
        QTest::newRow("half a character") << u"a"_s + QChar(0xd83e) << HandleProblem::Unusable;
    }

    void refuses()
    {
        QFETCH(QString, text);
        QFETCH(const HandleProblem, problem);
        QVERIFY(!cleanHandle(text));
        HandleProblem told = HandleProblem::None;
        QVERIFY(!cleanHandle(text, &told));
        QCOMPARE(told, problem);
    }

    void sameHandle_data()
    {
        QTest::addColumn<QString>("a");
        QTest::addColumn<QString>("b");
        QTest::addColumn<bool>("same");
        QTest::newRow("equal") << u"school"_s << u"school"_s << true;
        QTest::newRow("latin case") << u"School"_s << u"sCHOOL"_s << true;
        QTest::newRow("cyrillic case") << u"ШКОЛА"_s << u"школа"_s << true;
        QTest::newRow("greek final sigma") << u"ΟΔΟΣ"_s << u"οδος"_s << true;
        QTest::newRow("accents") << u"École"_s << u"école"_s << true;
        QTest::newRow("different") << u"school"_s << u"school 2"_s << false;
        QTest::newRow("accent and none") << u"ecole"_s << u"école"_s << false;
        QTest::newRow("scripts") << u"а"_s << u"a"_s << false;
    }

    void sameHandle()
    {
        QFETCH(QString, a);
        QFETCH(QString, b);
        QFETCH(bool, same);
        QCOMPARE(isSameHandle(a, b), same);
        QCOMPARE(isSameHandle(b, a), same);
    }
};

QTEST_GUILESS_MAIN(TestProfileHandle)
#include "tst_profilehandle.moc"
