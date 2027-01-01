// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "savefolders.h"
#include "testfiles.h"

#include <QDir>
#include <QTemporaryDir>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestSaveFolders : public QObject
{
    Q_OBJECT

private slots:
    void usual()
    {
        const QTemporaryDir home;
        QVERIFY(qputenv("HOME", home.path().toLocal8Bit()));
        QVERIFY(qputenv("XDG_CONFIG_HOME", home.filePath(u"config"_s).toLocal8Bit()));
        QVERIFY(QDir(home.path()).mkpath(u"config"_s));
        QVERIFY(QDir(home.path()).mkpath(u"Papers"_s));
        QVERIFY(QDir(home.path()).mkpath(u"Pictures"_s));
        QVERIFY(QDir(home.path()).mkpath(u"Music"_s));
        QVERIFY(QFile::setPermissions(home.filePath(u"Music"_s), QFile::ReadOwner));
        QVERIFY(writeFile(home.filePath(u"config/user-dirs.dirs"_s),
                          "XDG_DOCUMENTS_DIR=\"$HOME/Papers\"\nXDG_DESKTOP_DIR=\"$HOME/\"\n"));
        const QStringList folders = usualSaveFolders();
        // Downloads doesn't exist and Videos neither; there is no desktop folder.
        QStringList expected{home.filePath(u"Downloads"_s), home.filePath(u"Papers"_s),
                             home.filePath(u"Pictures"_s)};
        if (QFileInfo(home.filePath(u"Music"_s)).isWritable())
            expected << home.filePath(u"Music"_s);
        QCOMPARE(folders, expected);
        QVERIFY(!QFile::exists(folders.front()));
    }

    void shown_data()
    {
        QTest::addColumn<QString>("path");
        QTest::addColumn<QString>("shown");

        QTest::newRow("in home") << u"/home/kid/Downloads"_s << u"~/Downloads"_s;
        QTest::newRow("home") << u"/home/kid"_s << u"~"_s;
        QTest::newRow("beside home") << u"/home/kidding/a"_s << u"/home/kidding/a"_s;
        QTest::newRow("elsewhere") << u"/media/stick"_s << u"/media/stick"_s;
        QTest::newRow("nothing") << QString() << QString();
    }

    void shown()
    {
        QFETCH(QString, path);
        QTEST(shownPath(path, u"/home/kid"_s), "shown");
    }
};

QTEST_GUILESS_MAIN(TestSaveFolders)
#include "tst_savefolders.moc"
