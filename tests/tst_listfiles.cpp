// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "listfiles.h"
#include "testfiles.h"

#include <QCryptographicHash>
#include <QDir>
#include <QTemporaryDir>
#include <QTest>

#include <functional>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestListFiles : public QObject
{
    Q_OBJECT

private:
    static QByteArray checksum(const QByteArray &content)
    {
        return QCryptographicHash::hash(content, QCryptographicHash::Sha256).toHex();
    }
    static QByteArray line(const QByteArray &content, const QByteArray &name)
    {
        return QCryptographicHash::hash(content, QCryptographicHash::Blake2b_256).toHex() + "  "
                + name + '\n';
    }

    // A folder as tools/fetch_deps.py makes it.
    struct Lists
    {
        Lists()
        {
            add(u"LICENSE.md"_s, "terms");
            add(u"data/lists/catalog.json"_s, "[]");
            // More than there are processors.
            for (int i = 0; i < 100; ++i)
                add(u"data/lists/%1/list.txt"_s.arg(i), QByteArray(1000 * i, 'x'));
            write(u"B2SUMS"_s, sums);
        }

        void write(const QString &name, const QByteArray &content) const
        {
            QDir().mkpath(QFileInfo(path(name)).path());
            QVERIFY(writeFile(path(name), content));
        }
        void add(const QString &name, const QByteArray &content)
        {
            write(name, content);
            sums += line(content, name.toUtf8());
        }
        QString path(const QString &name) const { return directory.filePath(name); }
        QString usable() const { return usableLists(directory.path(), checksum(sums)); }

        QTemporaryDir directory;
        QByteArray sums;
    };

private slots:
    void complete()
    {
        const Lists lists;
        QCOMPARE(lists.usable(), lists.path(u"data"_s));
    }

    void unusable_data()
    {
        QTest::addColumn<std::function<void(Lists &)>>("change");

        const auto row = [](const char *name, std::function<void(Lists &)> change) {
            QTest::newRow(name) << std::move(change);
        };
        row("no folder", [](Lists &lists) { QDir(lists.directory.path()).removeRecursively(); });
        row("no list of files", [](Lists &lists) { QFile::remove(lists.path(u"B2SUMS"_s)); });
        row("another version", [](Lists &lists) {
            lists.write(u"data/lists/catalog.json"_s, "[1]");
            QByteArray sums = lists.sums;
            const QByteArray name = "data/lists/catalog.json";
            sums.replace(line("[]", name), line("[1]", name));
            lists.write(u"B2SUMS"_s, sums);
        });
        row("a file is missing",
            [](Lists &lists) { QFile::remove(lists.path(u"data/lists/7/list.txt"_s)); });
        row("a file is cut off",
            [](Lists &lists) { QFile::resize(lists.path(u"data/lists/99/list.txt"_s), 500); });
        row("one letter is different", [](Lists &lists) {
            QByteArray content(99000, 'x');
            content[50000] = 'y';
            lists.write(u"data/lists/99/list.txt"_s, content);
        });
        row("a folder in place of a file", [](Lists &lists) {
            QFile::remove(lists.path(u"data/lists/catalog.json"_s));
            QDir().mkpath(lists.path(u"data/lists/catalog.json"_s));
        });
    }

    void unusable()
    {
        QFETCH(const std::function<void(Lists &)>, change);
        Lists lists;
        change(lists);
        QCOMPARE(lists.usable(), QString());
    }

    // What the engine doesn't read can't keep it from working.
    void damagedNotice()
    {
        const Lists lists;
        lists.write(u"LICENSE.md"_s, "other terms");
        QCOMPARE(lists.usable(), lists.path(u"data"_s));
    }

    void nothingKnown()
    {
        const Lists lists;
        QCOMPARE(usableLists(lists.directory.path(), {}), QString());
        // Complete, but there is no data in it.
        lists.write(u"B2SUMS"_s, "");
        QCOMPARE(usableLists(lists.directory.path(), checksum("")), QString());
    }

    void besideProgram_data()
    {
        QTest::addColumn<QString>("entry");
        QTest::newRow("program") << u"version/bin/wakaba"_s;
        QTest::newRow("current directory") << u"current/bin/wakaba"_s;
        QTest::newRow("launcher") << u"local/bin/wakaba"_s;
        QTest::newRow("launcher chain") << u"launcher"_s;
    }

    void besideProgram()
    {
        QFETCH(const QString, entry);
        const Lists lists;
        QTemporaryDir installation;
        const QDir root(installation.path());
        QVERIFY(root.mkpath(u"version/bin"_s));
        QVERIFY(root.mkpath(u"local/bin"_s));
        const QString program = root.filePath(u"version/bin/wakaba"_s);
        QVERIFY(writeFile(program, "program"));
        QVERIFY(QFile::link(lists.directory.path(), root.filePath(u"version/bin/wakaba-lists"_s)));
        QVERIFY(QFile::link(root.filePath(u"version"_s), root.filePath(u"current"_s)));
        QVERIFY(QFile::link(program, root.filePath(u"local/bin/wakaba"_s)));
        QVERIFY(QFile::link(root.filePath(u"local/bin/wakaba"_s), root.filePath(u"launcher"_s)));
        const QString expected = root.filePath(u"version/bin/wakaba-lists/data"_s);
        QCOMPARE(usableListsBeside(root.filePath(entry), checksum(lists.sums)), expected);
        // Resolving a launcher must not bypass the version or integrity check.
        QCOMPARE(usableListsBeside(root.filePath(entry), "other"), QString());
    }

    void missingProgram()
    {
        QTemporaryDir installation;
        const QDir root(installation.path());
        QVERIFY(QFile::link(root.filePath(u"missing"_s), root.filePath(u"launcher"_s)));
        QCOMPARE(usableListsBeside(root.filePath(u"missing"_s), "known"), QString());
        QCOMPARE(usableListsBeside(root.filePath(u"launcher"_s), "known"), QString());
    }
};

QTEST_GUILESS_MAIN(TestListFiles)

#include "tst_listfiles.moc"
