// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "privatedirectory.h"
#include "testfiles.h"

#include <QDir>
#include <QFileInfo>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestPrivateDirectory : public QObject
{
    Q_OBJECT

private slots:
    void inspectionDoesNotCreateOrChangeAnything()
    {
        QTemporaryDir temporary;
        const auto before = QFileInfo(temporary.path()).permissions();
        QVERIFY(isPrivateDirectory(temporary.path()));
        QCOMPARE(QFileInfo(temporary.path()).permissions(), before);
        const QString missing = temporary.filePath(u"missing"_s);
        QVERIFY(!isPrivateDirectory(missing));
        QVERIFY(!QFileInfo::exists(missing));
    }
    void createsAnOwnerOnlyDirectory()
    {
        QTemporaryDir temporary;
        const QString path = temporary.filePath(u"cache/files"_s);
        QCOMPARE(privateDirectory(path), path);
        QVERIFY(QFileInfo(path).isDir());
        const auto others = QFile::ReadGroup | QFile::WriteGroup | QFile::ExeGroup
                | QFile::ReadOther | QFile::WriteOther | QFile::ExeOther;
        QVERIFY(!(QFileInfo(path).permissions() & others));
    }

    void returnsTheProtectedCanonicalPath()
    {
        QTemporaryDir temporary;
        const QString real = temporary.filePath(u"real"_s);
        QVERIFY(QDir().mkpath(real));
        const QString alias = temporary.filePath(u"alias"_s);
        QVERIFY(QFile::link(real, alias));
        QCOMPARE(privateDirectory(QDir(alias).filePath(u"files"_s)),
                 QDir(real).filePath(u"files"_s));
    }

    // As /home on some computers.
    void onlySearchableOnTheWay()
    {
        QTemporaryDir temporary;
        const QString way = temporary.filePath(u"way"_s);
        const QString path = way + u"/files"_s;
        QVERIFY(QDir().mkpath(path));
        QVERIFY(QFile::setPermissions(way, QFile::ExeOwner));
        const auto restore = qScopeGuard([&] {
            QFile::setPermissions(way, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        });
        QVERIFY(isPrivateDirectory(path));
        QCOMPARE(privateDirectory(path), path);
    }

    void refusesAFileWithoutChangingIt()
    {
        QTemporaryDir temporary;
        const QString path = temporary.filePath(u"file"_s);
        QVERIFY(writeFile(path, "mine"));
        QVERIFY(privateDirectory(path).isEmpty());
        QCOMPARE(readFile(path), QByteArray("mine"));
        QVERIFY(privateDirectory({}).isEmpty());
    }

    void privateAncestorProtectsItsSharedChildren()
    {
        QTemporaryDir temporary;
        const auto owner = QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner;
        const auto shared = owner | QFile::ReadOther | QFile::WriteOther | QFile::ExeOther;
        const QString parent = temporary.filePath(u"shared"_s);
        QVERIFY(QDir().mkpath(parent));
        QVERIFY(QFile::setPermissions(parent, shared));
        const QString path = QDir(parent).filePath(u"files"_s);
        QCOMPARE(privateDirectory(path), path);
        QVERIFY(QFileInfo(parent).permissions() & QFile::WriteOther);
        QVERIFY(!(QFileInfo(path).permissions() & QFile::WriteOther));
        QVERIFY(privateDirectory(QDir::rootPath()).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestPrivateDirectory)
#include "tst_privatedirectory.moc"
