// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "filename.h"

#include <QDir>
#include <QFile>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTest>

#include <array>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestFileName : public QObject
{
    Q_OBJECT

private:
    // What has to be true of every result, whatever went in.
    static bool isSafe(const QString &name)
    {
        const auto fail = [&](const char *reason) {
            qWarning() << reason << name << name.toUcs4();
            return false;
        };
        if (name.isEmpty() || name.trimmed() != name)
            return fail("empty, or blanks at an end");
        if (name.startsWith(u'.') || name.endsWith(u'.'))
            return fail("a dot at an end");
        if (name.toUtf8().size() > 220)
            return fail("too long");
        if (QString::fromUtf8(name.toUtf8()) != name)
            return fail("can't be stored");
        for (const char32_t character : name.toUcs4()) {
            const QChar::Category category = QChar::category(character);
            if (category == QChar::Other_Control || category == QChar::Other_Format
                || category == QChar::Other_Surrogate || category == QChar::Other_PrivateUse
                || category == QChar::Separator_Line || category == QChar::Separator_Paragraph
                || (category == QChar::Separator_Space && character != ' '))
                return fail("invisible");
            if (character < 0x80 && strchr("/\\:*?\"<>|", int(character)))
                return fail("forbidden");
        }
        if (name.contains(u"  "))
            return fail("a gap");
        return QDir::cleanPath(u"/a/b/"_s + name) == u"/a/b/"_s + name || fail("another folder");
    }

private slots:
    void cleaning_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QString>("safe");

        const auto same = [](const char *tag, const QString &name) {
            QTest::newRow(tag) << name << name;
        };
        same("plain", u"volcano.pdf"_s);
        same("blanks and signs", u"My volcano (1) - 50% & more_v2.pdf"_s);
        same("no ending", u"README"_s);
        same("several dots", u"volcano.2026.tar.gz"_s);
        same("accents", u"Vulkanausbr\u00fcche \u00e0 la carte.pdf"_s);
        same("Japanese", u"\u706b\u5c71.pdf"_s);
        same("Hebrew", u"\u05d4\u05e8 \u05d2\u05e2\u05e9.pdf"_s);
        same("emoji", u"\U0001f30b.png"_s);
        same("dash first", u"-rf"_s);
        same("tilde", u"~volcano"_s);

        QTest::newRow("folders") << u"../../.bashrc"_s << u"_.._.bashrc"_s;
        QTest::newRow("whole path") << u"/etc/passwd"_s << u"_etc_passwd"_s;
        QTest::newRow("Windows path") << uR"(C:\Windows\a.dll)"_s << u"C__Windows_a.dll"_s;
        QTest::newRow("this folder") << u"."_s << u"download"_s;
        QTest::newRow("folder above") << u".."_s << u"download"_s;
        QTest::newRow("looks like a slash")
                << u"a\u2044b\u2215c\uff0fd\uff3ce.pdf"_s << u"a_b_c_d_e.pdf"_s;

        QTest::newRow("hidden") << u".profile"_s << u"profile"_s;
        QTest::newRow("hidden behind blanks") << u" . .\u00a0.profile"_s << u"profile"_s;
        QTest::newRow("hidden behind nothing") << u"\u200b.profile"_s << u"profile"_s;
        QTest::newRow("dots at the end") << u"volcano.exe. . "_s << u"volcano.exe"_s;

        QTest::newRow("control characters")
                << u"vol\u0001ca\u007fno\u009b.pdf"_s << u"volcano.pdf"_s;
        QTest::newRow("nul") << QString::fromUtf16(u"a.pdf\0.exe", 10) << u"a.pdf.exe"_s;
        QTest::newRow("lines") << u"vol\r\ncano\t.pdf"_s << u"vol cano .pdf"_s;
        QTest::newRow("terminal commands") << u"\u001b[2Jvolcano.pdf"_s << u"[2Jvolcano.pdf"_s;

        // Shown as "volcano_exe.pdf" by programs that follow the character.
        QTest::newRow("reversed") << u"volcano_\u202efdp.exe"_s << u"volcano_fdp.exe"_s;
        QTest::newRow("isolates") << u"a\u2066b\u2067c\u2069.pdf"_s << u"abc.pdf"_s;
        QTest::newRow("marks") << u"a\u200eb\u200fc\u061c.pdf"_s << u"abc.pdf"_s;
        QTest::newRow("invisible")
                << u"a\u200b\u2060\ufeff\u00ad\u034f\u3164\ufe0f.pdf"_s << u"a.pdf"_s;
        QTest::newRow("tags") << u"a\U000e0041\U000e007f.pdf"_s << u"a.pdf"_s;
        QTest::newRow("private use") << u"a\ue000.pdf"_s << u"a.pdf"_s;
        QTest::newRow("ending out of sight")
                << u"volcano.pdf"_s + QString(80, u' ') + u".exe"_s << u"volcano.pdf .exe"_s;
        QTest::newRow("out of sight with other blanks")
                << u"volcano.pdf"_s + QString(80, u'\u2003') + QString(9, u'\u2800') + u".exe"_s
                << u"volcano.pdf .exe"_s;

        QTest::newRow("markup") << u"<img src=\"http://a/\">.pdf"_s
                                << u"_img src=_http___a___.pdf"_s;
        QTest::newRow("wildcards") << u"a*b?.pdf"_s << u"a_b_.pdf"_s;
        QTest::newRow("stream") << u"a.txt:hidden.exe"_s << u"a.txt_hidden.exe"_s;
        QTest::newRow("device") << u"CON"_s << u"_CON"_s;
        QTest::newRow("device with ending") << u"nul.tar.gz"_s << u"_nul.tar.gz"_s;
        QTest::newRow("device with number") << u"Com7 .txt"_s << u"_Com7 .txt"_s;
        QTest::newRow("no device") << u"console.txt"_s << u"console.txt"_s;

        QTest::newRow("empty") << QString() << u"download"_s;
        QTest::newRow("only blanks") << u" \t\n"_s << u"download"_s;
        QTest::newRow("only invisible") << u"\u202e\u200b"_s << u"download"_s;
        QTest::newRow("only an ending") << u".pdf"_s << u"pdf"_s;
        QTest::newRow("two ways to write it")
                << u"Ausbru\u0308che.pdf"_s << u"Ausbr\u00fcche.pdf"_s;

        QTest::newRow("long") << QString(5000, u'a') + u".pdf"_s << QString(196, u'a') + u".pdf"_s;
        QTest::newRow("long, two endings")
                << QString(300, u'a') + u".tar.gz"_s << QString(193, u'a') + u".tar.gz"_s;
        QTest::newRow("long ending")
                << u"a."_s + QString(300, u'b') << u"a."_s + QString(198, u'b');
        QTest::newRow("long, three bytes each")
                << QString(300, u'\u706b') + u".pdf"_s << QString(65, u'\u706b') + u".pdf"_s;
        QTest::newRow("cut at a blank")
                << QString(195, u'a') + u" bcd.pdf"_s << QString(195, u'a') + u".pdf"_s;
        // One character of a thousand marks can't be cut, so nothing of it stays.
        QTest::newRow("one long character")
                << u'a' + QString(1000, u'\u0315') + u".pdf"_s << u"download.pdf"_s;
        QTest::newRow("device after cutting")
                << u"nul"_s + u'a' + QString(1000, u'\u0315') + u".pdf"_s << u"_nul.pdf"_s;
    }

    void cleaning()
    {
        QFETCH(QString, name);
        QTEST(safeFileName(name), "safe");
        QVERIFY(isSafe(safeFileName(name)));
    }

    // Half of a character that takes two places in memory.
    void brokenText()
    {
        for (const char16_t half : {u'\xd83c', u'\xdf0b'}) {
            const QString safe = safeFileName(u'a' + QString(QChar(half)) + u".pdf"_s);
            QVERIFY(isSafe(safe));
            QVERIFY(safe.startsWith(u'a') && safe.endsWith(u".pdf"));
        }
    }

    // Names of characters that mean something here, in every order.
    void anything()
    {
        static constexpr auto characters = std::to_array<char32_t>({
                '.',    '.',    '/',    '\\',   ' ',    ' ',     '\t',    '\n',    0,
                0x1b,   '~',    '-',    ':',    '*',    'a',     'c',     'o',     'n',
                '1',    0xb9,   0xa0,   0xad,   0x300,  0x315,   0x34f,   0x200b,  0x200d,
                0x202e, 0x2028, 0x2066, 0x2800, 0x3164, 0x5d0,   0x706b,  0xd800,  0xdfff,
                0xe000, 0xfe0f, 0xfeff, 0xff0f, 0xffff, 0x1f30b, 0x1f468, 0xe0041, 0x10ffff,
        });
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        QRandomGenerator random(20261226);
        for (int round = 0; round < 20000; ++round) {
            QString name;
            for (int left = random.bounded(round % 100 == 0 ? 600 : 12); left > 0; --left) {
                const char32_t character = characters[random.bounded(int(characters.size()))];
                if (character >= 0xd800 && character < 0xe000)
                    name += QChar(char16_t(character));
                else
                    name += QChar::fromUcs4(character);
            }
            const QString safe = safeFileName(name);
            QVERIFY(isSafe(safe));
            QCOMPARE(safeFileName(safe), safe);
            if (round % 20 == 0) {
                const QString numbered = numberedFileName(safe, 99999);
                QCOMPARE(safeFileName(numbered).toUtf8().size() <= 200, true);
                QFile file(folder.filePath(numbered));
                QVERIFY2(file.open(QIODevice::WriteOnly), qPrintable(file.errorString()));
                QVERIFY(file.remove());
            }
        }
        QVERIFY(QDir(folder.path())
                        .isEmpty(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot));
    }

    void numbers_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QString>("numbered");

        QTest::newRow("ending") << u"volcano.pdf"_s << u"volcano (2).pdf"_s;
        QTest::newRow("none") << u"README"_s << u"README (2)"_s;
        QTest::newRow("two") << u"volcano.tar.gz"_s << u"volcano (2).tar.gz"_s;
        QTest::newRow("dots") << u"volcano 1.2.pdf"_s << u"volcano 1.2 (2).pdf"_s;
        QTest::newRow("percent") << u"100%1.pdf"_s << u"100%1 (2).pdf"_s;
    }

    void numbers()
    {
        QFETCH(QString, name);
        QCOMPARE(numberedFileName(name, 0), name);
        QTEST(numberedFileName(name, 2), "numbered");
    }
};

QTEST_GUILESS_MAIN(TestFileName)
#include "tst_filename.moc"
