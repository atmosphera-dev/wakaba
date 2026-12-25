// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "jsonfile.h"
#include "testfiles.h"

#include <QDir>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestJsonFile : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    QString m_path;

    static void addOne(QJsonObject &content) { content.insert("one"_L1, 1); }

    static QJsonObject parse(const QByteArray &json)
    {
        return QJsonDocument::fromJson(json).object();
    }

    QJsonObject onDisk() const { return parse(readFile(m_path)); }

private slots:
    void initTestCase() { QVERIFY(m_dir.isValid()); }

    void init() { m_path = m_dir.filePath(QString::fromLatin1(QTest::currentTestFunction())); }

    void missingFileIsCreatedByTheFirstWrite()
    {
        m_path += u"/new/directory/file.json"_s;
        JsonFile file(m_path);
        QCOMPARE(file.status(), JsonFileStatus::Missing);
        QVERIFY(file.isUsable());
        QVERIFY(!QFile::exists(m_path));

        QCOMPARE(file.update(addOne), JsonWriteResult::Written);
        QCOMPARE(file.status(), JsonFileStatus::Ok);
        QCOMPARE(file.content(), parse(R"({"one": 1})"));
        QCOMPARE(onDisk(), file.content());
    }

    void readsBack()
    {
        QVERIFY(writeFile(m_path, R"({"two": 2})"));
        JsonFile file(m_path);
        QCOMPARE(file.status(), JsonFileStatus::Ok);
        QCOMPARE(file.content(), parse(R"({"two": 2})"));
    }

    void updateKeepsChangesMadeByOthers()
    {
        JsonFile file(m_path);
        QVERIFY(writeFile(m_path, R"({"two": 2})"));
        QCOMPARE(file.update(addOne), JsonWriteResult::Written);
        QCOMPARE(onDisk(), parse(R"({"one": 1, "two": 2})"));
    }

    void invalidFile_data()
    {
        QTest::addColumn<QByteArray>("bytes");
        QTest::newRow("empty") << QByteArray();
        QTest::newRow("text") << QByteArray("hello");
        QTest::newRow("cut short") << QByteArray(R"({"one": 1)");
        QTest::newRow("array") << QByteArray("[1]");
        QTest::newRow("refused by the validator") << QByteArray(R"({"refuse": 1})");
    }

    void invalidFile()
    {
        QFETCH(QByteArray, bytes);
        QVERIFY(writeFile(m_path, bytes));
        JsonFile file(m_path, [](const QJsonObject &o) { return !o.contains("refuse"_L1); });
        QCOMPARE(file.status(), JsonFileStatus::Invalid);
        QVERIFY(!file.isUsable());
        QVERIFY(file.content().isEmpty());

        QCOMPARE(file.update(addOne), JsonWriteResult::Refused);
        QCOMPARE(readFile(m_path), bytes);

        QCOMPARE(file.reset({}), JsonWriteResult::Written);
        QCOMPARE(file.status(), JsonFileStatus::Ok);
        QCOMPARE(file.update(addOne), JsonWriteResult::Written);
        QCOMPARE(onDisk(), parse(R"({"one": 1})"));
    }

    void fileThatBecameInvalidIsNotOverwritten()
    {
        JsonFile file(m_path);
        QVERIFY(writeFile(m_path, "hello"));
        QCOMPARE(file.update(addOne), JsonWriteResult::Refused);
        QCOMPARE(file.status(), JsonFileStatus::Invalid);
        QCOMPARE(readFile(m_path), QByteArray("hello"));
    }

    void unreadableFile()
    {
        const QByteArray bytes = R"({"two": 2})";
        QVERIFY(writeFile(m_path, bytes));
        QVERIFY(QFile::setPermissions(m_path, {}));
        if (QFile(m_path).open(QIODevice::ReadOnly))
            QSKIP("this user can read every file");

        JsonFile file(m_path);
        QCOMPARE(file.status(), JsonFileStatus::Unreadable);
        QCOMPARE(file.update(addOne), JsonWriteResult::Refused);
        QVERIFY(QFile::setPermissions(m_path, QFile::ReadOwner | QFile::WriteOwner));
        QCOMPARE(readFile(m_path), bytes);
    }

    void directoryInPlaceOfTheFile()
    {
        QVERIFY(QDir().mkpath(m_path));
        JsonFile file(m_path);
        QCOMPARE(file.status(), JsonFileStatus::Unreadable);
        QCOMPARE(file.update(addOne), JsonWriteResult::Refused);
        QCOMPARE(file.reset({}), JsonWriteResult::Failed);
        QCOMPARE(file.status(), JsonFileStatus::Unreadable);
    }

    void failedWriteKeepsContent()
    {
        QVERIFY(writeFile(m_path, "a file, not a directory"));
        JsonFile file(m_path + u"/file.json"_s);
        QCOMPARE(file.status(), JsonFileStatus::Missing);
        QCOMPARE(file.update(addOne), JsonWriteResult::Failed);
        QVERIFY(file.content().isEmpty());
    }

    void usableFileIsNotReset()
    {
        QVERIFY(writeFile(m_path, R"({"two": 2})"));
        JsonFile file(m_path);
        QCOMPARE(file.reset({}), JsonWriteResult::Refused);
        QCOMPARE(onDisk(), parse(R"({"two": 2})"));
    }
};

QTEST_GUILESS_MAIN(TestJsonFile)
#include "tst_jsonfile.moc"
