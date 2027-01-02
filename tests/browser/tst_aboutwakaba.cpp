// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "aboutwakaba.h"

#include <QFile>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestAboutWakaba : public QObject
{
    Q_OBJECT

private slots:
    void version()
    {
        QCOMPARE(shownVersion(u""_s), u"Not released yet"_s);
        QCOMPARE(shownVersion(u"0.1.0"_s), u"0.1.0"_s);
    }

    void commit()
    {
        QCOMPARE(shownCommit(u""_s), u"Unknown"_s);
        QCOMPARE(shownCommit(u"9ec46c4abc"_s), u"9ec46c4abc"_s);
        QCOMPARE(shownCommit(u"9ec46c4abc+"_s), u"9ec46c4abc, with changes"_s);
    }

    void emptyLines()
    {
        QCOMPARE(withoutEmptyLines(u"\n  \n    Title\n\ntext \n\n"_s), u"    Title\n\ntext"_s);
        QCOMPARE(withoutEmptyLines(u"  Title"_s), u"  Title"_s);
        QCOMPARE(withoutEmptyLines(u""_s), u""_s);
    }

    void facts()
    {
        QStringList names;
        const QVariantList facts = AboutWakaba().facts();
        for (const QVariant &fact : facts) {
            names << fact.toMap().value(u"name"_s).toString();
            QVERIFY2(!fact.toMap().value(u"value"_s).toString().isEmpty(),
                     qPrintable(names.last()));
        }
        QCOMPARE(names,
                 (QStringList{u"Version"_s, u"Commit"_s, u"Alloy"_s, u"Chromium"_s, u"Qt"_s}));
    }

    // The text belongs to the license that is named.
    void licenses()
    {
        const QHash<QString, QString> titles{
                {u"GPL-3.0-or-later"_s, u"GNU GENERAL PUBLIC LICENSE"_s},
                {u"LGPL-3.0-or-later"_s, u"GNU LESSER GENERAL PUBLIC LICENSE"_s},
                {u"LGPL-3.0-only"_s, u"GNU LESSER GENERAL PUBLIC LICENSE"_s},
                {u"BSD-3-Clause"_s, u"Redistribution and use in source and binary forms"_s},
                {u"MPL-2.0"_s, u"Mozilla Public License Version 2.0"_s},
                {u"OFL-1.1"_s, u"SIL OPEN FONT LICENSE Version 1.1"_s},
                {u"MIT"_s, u"MIT License"_s},
        };
        const AboutWakaba about;
        const QVariantList licenses = about.licenses();
        QHash<QString, QString> artwork{
                {u"Logo"_s, QFINDTESTDATA("../../assets/logo/LICENSE")},
                {u"Profile icons"_s, QFINDTESTDATA("../../assets/profile-icons/LICENSE")},
        };
        // Without the lists, there is no line about them.
        const QString lists = QStringLiteral(WAKABA_LISTS_DIR);
        bool isListsNamed = false;
        QCOMPARE(licenses.size(), lists.isEmpty() ? 12 : 13);
        for (int row = 0; row < licenses.size(); ++row) {
            const QString name = licenses.at(row).toMap().value(u"name"_s).toString();
            const QString license = licenses.at(row).toMap().value(u"license"_s).toString();
            if (artwork.contains(name)) {
                QCOMPARE(license, u"Non-commercial use only"_s);
                QFile file(artwork.take(name));
                QVERIFY(file.open(QIODevice::ReadOnly));
                QCOMPARE(about.licenseText(row), QString::fromUtf8(file.readAll()).trimmed());
                continue;
            }
            if (name == u"Filter lists"_s) {
                isListsNamed = true;
                QCOMPARE(license, u"Each list has its own"_s);
                for (const QString &part : {u"/LICENSE.md"_s, u"/REUSE.toml"_s}) {
                    QFile file(lists + part);
                    QVERIFY(file.open(QIODevice::ReadOnly));
                    QVERIFY2(about.licenseText(row).contains(
                                     QString::fromUtf8(file.readAll()).trimmed()),
                             qPrintable(part));
                }
                continue;
            }
            QVERIFY2(titles.contains(license), qPrintable(license));
            QVERIFY2(about.licenseText(row).contains(titles.value(license)), qPrintable(license));
        }
        QVERIFY(artwork.isEmpty());
        QCOMPARE(isListsNamed, !lists.isEmpty());
        // Not only the notes that Alloy has about its own.
        QVERIFY(about.licenseText(1).contains(u"Alloy License"_s));
        QCOMPARE(about.licenseText(-1), QString());
        QCOMPARE(about.licenseText(int(licenses.size())), QString());
    }
};

QTEST_GUILESS_MAIN(TestAboutWakaba)
#include "tst_aboutwakaba.moc"
