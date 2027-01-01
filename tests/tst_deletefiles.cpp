// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "deletefiles.h"
#include "testfiles.h"

#include <QDir>
#include <QTemporaryDir>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestDeleteFiles : public QObject
{
    Q_OBJECT

private slots:
    void deletesFilesAndDirectories()
    {
        QTemporaryDir dir;
        const QString folder = dir.filePath(u"folder"_s);
        QVERIFY(QDir().mkpath(folder + u"/inside"_s));
        QVERIFY(writeFile(folder + u"/inside/.hidden"_s, "x"));
        QVERIFY(writeFile(dir.filePath(u"file"_s), "x"));
        QVERIFY(isRealDirectory(folder));
        QVERIFY(!isRealDirectory(dir.filePath(u"file"_s)));
        QVERIFY(deleteWhatIsAt(folder));
        QVERIFY(deleteWhatIsAt(dir.filePath(u"file"_s)));
        QVERIFY(QDir(dir.path()).isEmpty());
        // Nothing is there, which is what was wanted.
        QVERIFY(deleteWhatIsAt(folder));
    }

    void followsNoLinks()
    {
        QTemporaryDir dir;
        const QString precious = dir.filePath(u"outside/precious"_s);
        QVERIFY(QDir().mkpath(dir.filePath(u"outside"_s)));
        QVERIFY(writeFile(precious, "data"));
        QVERIFY(QDir().mkpath(dir.filePath(u"folder"_s)));
        QVERIFY(QFile::link(dir.filePath(u"outside"_s), dir.filePath(u"folder/link"_s)));
        QVERIFY(QFile::link(dir.filePath(u"outside"_s), dir.filePath(u"link"_s)));
        QVERIFY(QFile::link(dir.filePath(u"nowhere"_s), dir.filePath(u"broken"_s)));
        QVERIFY(!isRealDirectory(dir.filePath(u"link"_s)));
        for (const QString &name : {u"folder"_s, u"link"_s, u"broken"_s})
            QVERIFY(deleteWhatIsAt(dir.filePath(name)));
        QCOMPARE(QDir(dir.path()).entryList(QDir::AllEntries | QDir::System | QDir::NoDotAndDotDot),
                 QStringList(u"outside"_s));
        QCOMPARE(readFile(precious), QByteArray("data"));
    }
};

QTEST_GUILESS_MAIN(TestDeleteFiles)
#include "tst_deletefiles.moc"
