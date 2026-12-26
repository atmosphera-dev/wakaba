// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "savetarget.h"
#include "testfiles.h"

#include <QDir>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestSaveTarget : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<QTemporaryDir> m_folder;

    QString in(const QString &name) const { return m_folder->filePath(name); }

    QStringList files() const
    {
        return QDir(m_folder->path())
                .entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot,
                           QDir::Name);
    }

    std::variant<SaveTarget, SaveProblem> create(const QString &name = u"a.pdf"_s) const
    {
        return SaveTarget::create(m_folder->path(), name);
    }

private slots:
    void init()
    {
        m_folder = std::make_unique<QTemporaryDir>();
        QVERIFY(m_folder->isValid());
    }

    void saving()
    {
        {
            auto result = create();
            auto &target = std::get<SaveTarget>(result);
            QCOMPARE(target.path(), in(u"a.pdf"_s));
            QCOMPARE(files(), {u"a.pdf"_s});
            QVERIFY(writeFile(target.workingPath(), "lava"));
            QVERIFY(QFileInfo(target.workingPath()).isHidden());
            QCOMPARE(files().size(), 2);
            QCOMPARE(readFile(target.path()), QByteArray());

            QCOMPARE(target.finish(), std::nullopt);
            QCOMPARE(target.path(), in(u"a.pdf"_s));
        }
        QCOMPARE(files(), {u"a.pdf"_s});
        QCOMPARE(readFile(in(u"a.pdf"_s)), QByteArray("lava"));
        QVERIFY(!QFileInfo(in(u"a.pdf"_s)).isExecutable());
    }

    void emptyFileStays()
    {
        {
            auto result = create();
            auto &target = std::get<SaveTarget>(result);
            QVERIFY(writeFile(target.workingPath(), ""));
            QCOMPARE(target.finish(), std::nullopt);
        }
        QCOMPARE(files(), {u"a.pdf"_s});
    }

    void unfinishedLeavesNothing()
    {
        {
            auto result = create();
            QVERIFY(writeFile(std::get<SaveTarget>(result).workingPath(), "la"));
        }
        QCOMPARE(files(), {});
    }

    void assigningEndsTheFirst()
    {
        auto first = std::get<SaveTarget>(create());
        QVERIFY(writeFile(first.workingPath(), "la"));
        first = std::get<SaveTarget>(create(u"b.pdf"_s));
        QCOMPARE(files(), {u"b.pdf"_s});
        QCOMPARE(first.path(), in(u"b.pdf"_s));
    }

    void existingFilesAreLeftAlone()
    {
        QVERIFY(writeFile(in(u"a.pdf"_s), "mine"));
        QVERIFY(writeFile(in(u"a (1).pdf"_s), ""));
        QVERIFY(QDir(m_folder->path()).mkdir(u"a (2).pdf"_s));
        {
            auto result = create();
            auto &target = std::get<SaveTarget>(result);
            QCOMPARE(target.path(), in(u"a (3).pdf"_s));
            QVERIFY(writeFile(target.workingPath(), "lava"));
            QCOMPARE(target.finish(), std::nullopt);
        }
        QCOMPARE(files(),
                 QStringList({u"a (1).pdf"_s, u"a (2).pdf"_s, u"a (3).pdf"_s, u"a.pdf"_s}));
        QCOMPARE(readFile(in(u"a.pdf"_s)), QByteArray("mine"));
        QCOMPARE(readFile(in(u"a (1).pdf"_s)), QByteArray());
        QCOMPARE(readFile(in(u"a (3).pdf"_s)), QByteArray("lava"));
    }

    // Someone could leave a link to make us write somewhere else.
    void linksAreNotFollowed()
    {
        const QTemporaryDir elsewhere;
        const QString victim = elsewhere.filePath(u"victim"_s);
        QVERIFY(QFile::link(victim, in(u"a.pdf"_s)));
        auto result = create();
        auto &target = std::get<SaveTarget>(result);
        QCOMPARE(target.path(), in(u"a (1).pdf"_s));
        QVERIFY(!QFile::exists(victim));

        // Now the name we have is replaced by a link.
        QVERIFY(QFile::remove(target.path()) && QFile::link(victim, target.path()));
        QVERIFY(writeFile(target.workingPath(), "lava"));
        QCOMPARE(target.finish(), std::nullopt);
        QCOMPARE(target.path(), in(u"a (2).pdf"_s));
        QVERIFY(!QFile::exists(victim));
        QVERIFY(QFileInfo(in(u"a (1).pdf"_s)).isSymLink());
        QCOMPARE(readFile(target.path()), QByteArray("lava"));
    }

    void nameTakenByOthersMeanwhile()
    {
        auto result = create();
        auto &target = std::get<SaveTarget>(result);
        QVERIFY(writeFile(target.path(), "theirs"));
        QVERIFY(writeFile(target.workingPath(), "lava"));
        QCOMPARE(target.finish(), std::nullopt);
        QCOMPARE(target.path(), in(u"a (1).pdf"_s));
        QCOMPARE(readFile(in(u"a.pdf"_s)), QByteArray("theirs"));
        QCOMPARE(readFile(target.path()), QByteArray("lava"));
    }

    void nameTakenByOthersStaysWhenUnfinished()
    {
        {
            auto result = create();
            QVERIFY(writeFile(std::get<SaveTarget>(result).path(), "theirs"));
        }
        QCOMPARE(files(), {u"a.pdf"_s});
        QCOMPARE(readFile(in(u"a.pdf"_s)), QByteArray("theirs"));
    }

    void placeholderRemovedMeanwhile()
    {
        auto result = create();
        auto &target = std::get<SaveTarget>(result);
        QVERIFY(QFile::remove(target.path()));
        QVERIFY(writeFile(target.workingPath(), "lava"));
        QCOMPARE(target.finish(), std::nullopt);
        QCOMPARE(target.path(), in(u"a.pdf"_s));
        QCOMPARE(readFile(target.path()), QByteArray("lava"));
    }

    void sameNameTwice()
    {
        const auto first = create();
        const auto second = create();
        QCOMPARE(std::get<SaveTarget>(first).path(), in(u"a.pdf"_s));
        QCOMPARE(std::get<SaveTarget>(second).path(), in(u"a (1).pdf"_s));
    }

    void folderIsGone()
    {
        const auto missing = SaveTarget::create(in(u"no/folder"_s), u"a.pdf"_s);
        QCOMPARE(std::get<SaveProblem>(missing), SaveProblem::FolderGone);
        QVERIFY(writeFile(in(u"file"_s), ""));
        const auto file = SaveTarget::create(in(u"file"_s), u"a.pdf"_s);
        QCOMPARE(std::get<SaveProblem>(file), SaveProblem::FolderGone);

        QVERIFY(QDir(m_folder->path()).mkdir(u"soon gone"_s));
        auto result = SaveTarget::create(in(u"soon gone"_s), u"a.pdf"_s);
        QVERIFY(QDir(in(u"soon gone"_s)).removeRecursively());
        QCOMPARE(std::get<SaveTarget>(result).finish(), SaveProblem::FolderGone);
    }

    void workingFileIsGone()
    {
        auto result = create();
        QVERIFY(std::get<SaveTarget>(result).finish().has_value());
        result = SaveProblem::Other;
        QCOMPARE(files(), {});
    }

    void folderCannotBeWritten()
    {
        QVERIFY(QFile::setPermissions(m_folder->path(), QFile::ReadOwner | QFile::ExeOwner));
        const auto result = create();
        QVERIFY(QFile::setPermissions(m_folder->path(),
                                      QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        if (std::holds_alternative<SaveTarget>(result))
            QSKIP("this user can write everywhere");
        QCOMPARE(std::get<SaveProblem>(result), SaveProblem::NotAllowed);
        QCOMPARE(files(), {});
    }

    void nameTooLong()
    {
        const auto result = create(QString(300, u'a'));
        QCOMPARE(std::get<SaveProblem>(result), SaveProblem::NameTooLong);
        QCOMPARE(files(), {});
    }
};

QTEST_GUILESS_MAIN(TestSaveTarget)
#include "tst_savetarget.moc"
