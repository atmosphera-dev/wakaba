// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "globalsettings.h"
#include "testfiles.h"

#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>

#include <limits>

using namespace wakaba;
using namespace Qt::StringLiterals;

class FakeParent : public ParentSettingsSource
{
public:
    QHash<QString, SettingValue> values;

    std::optional<SettingValue> value(const QString &key) const override
    {
        const auto found = values.constFind(key);
        return found == values.cend() ? std::nullopt : std::optional(*found);
    }
};

class TestGlobalSettings : public QObject
{
    Q_OBJECT

private:
    const QString m_flag = u"flag"_s;
    const QString m_number = u"number"_s;
    const QString m_text = u"text"_s;
    const QList<SettingDeclaration> m_declarations{
            {m_flag, true},
            {m_number, qint64(5)},
            {m_text, u"default"_s},
    };
    const NoParentSettings m_noParent{};
    QTemporaryDir m_dir;
    QString m_path;

    GlobalSettings open() const { return GlobalSettings(m_declarations, m_path, m_noParent); }

    QJsonObject onDisk() const { return QJsonDocument::fromJson(readFile(m_path)).object(); }

private slots:
    void initTestCase() { QVERIFY(m_dir.isValid()); }

    void init()
    {
        m_path = m_dir.filePath(u"settings.json"_s);
        QFile::remove(m_path);
    }

    void defaultsWithoutAFile()
    {
        const GlobalSettings settings = open();
        QCOMPARE(settings.fileStatus(), JsonFileStatus::Missing);
        QVERIFY(settings.value(m_flag) == SettingValue(true));
        QVERIFY(settings.value(m_number) == SettingValue(qint64(5)));
        QVERIFY(settings.value(m_text) == SettingValue(u"default"_s));
        QVERIFY(settings.source(m_text) == SettingSource::Default);
        QVERIFY(!QFile::exists(m_path));
    }

    void storedValuesSurviveReopening()
    {
        const qint64 big = std::numeric_limits<qint64>::max();
        {
            GlobalSettings settings = open();
            QCOMPARE(settings.setValue(m_flag, false), SetSettingResult::Stored);
            QCOMPARE(settings.setValue(m_number, big), SetSettingResult::Stored);
            QCOMPARE(settings.setValue(m_text, u"мир"_s), SetSettingResult::Stored);
            QVERIFY(settings.value(m_flag) == SettingValue(false));
            // What would apply without it is still known.
            QVERIFY(settings.defaultValue(m_flag) == SettingValue(true));
            QVERIFY(!settings.defaultValue(u"unknown"_s));
        }
        const GlobalSettings settings = open();
        QCOMPARE(settings.fileStatus(), JsonFileStatus::Ok);
        QVERIFY(settings.value(m_flag) == SettingValue(false));
        QVERIFY(settings.value(m_number) == SettingValue(big));
        QVERIFY(settings.value(m_text) == SettingValue(u"мир"_s));
        QVERIFY(settings.source(m_flag) == SettingSource::Stored);
    }

    void storingTheDefaultCountsAsStored()
    {
        GlobalSettings settings = open();
        QCOMPARE(settings.setValue(m_flag, true), SetSettingResult::Stored);
        QVERIFY(settings.source(m_flag) == SettingSource::Stored);
    }

    void parentValueWins()
    {
        FakeParent parent;
        GlobalSettings settings(m_declarations, m_path, parent);
        QCOMPARE(settings.setValue(m_text, u"stored"_s), SetSettingResult::Stored);

        parent.values.insert(m_text, u"parent"_s);
        QVERIFY(settings.value(m_text) == SettingValue(u"parent"_s));
        QVERIFY(settings.source(m_text) == SettingSource::Parent);
        QCOMPARE(settings.setValue(m_text, u"other"_s), SetSettingResult::SetByParent);
        QCOMPARE(onDisk().value(m_text), u"stored"_s);
        QCOMPARE(settings.setValue(m_flag, false), SetSettingResult::Stored);

        parent.values.clear();
        QVERIFY(settings.value(m_text) == SettingValue(u"stored"_s));
        QVERIFY(settings.source(m_text) == SettingSource::Stored);
    }

    void wronglyTypedParentValueLocksTheDefault()
    {
        FakeParent parent;
        GlobalSettings settings(m_declarations, m_path, parent);
        QCOMPARE(settings.setValue(m_flag, false), SetSettingResult::Stored);

        parent.values.insert(m_flag, u"yes"_s);
        QVERIFY(settings.value(m_flag) == SettingValue(true));
        QVERIFY(settings.source(m_flag) == SettingSource::Parent);
        QCOMPARE(settings.setValue(m_flag, false), SetSettingResult::SetByParent);
        QCOMPARE(onDisk().value(m_flag), QJsonValue(false));
    }

    void unknownKey()
    {
        const QString unknown = u"unknown"_s;
        FakeParent parent;
        parent.values.insert(unknown, true);
        QVERIFY(writeFile(m_path, R"({"unknown": true})"));
        GlobalSettings settings(m_declarations, m_path, parent);
        QVERIFY(!settings.value(unknown));
        QVERIFY(!settings.source(unknown));
        QCOMPARE(settings.setValue(unknown, true), SetSettingResult::UnknownKey);
    }

    void wrongType()
    {
        GlobalSettings settings = open();
        QCOMPARE(settings.setValue(m_flag, u"true"_s), SetSettingResult::WrongType);
        QCOMPARE(settings.setValue(m_number, true), SetSettingResult::WrongType);
        QCOMPARE(settings.setValue(m_text, qint64(1)), SetSettingResult::WrongType);
        QVERIFY(!QFile::exists(m_path));
    }

    void wronglyTypedStoredValuesDoNotCount()
    {
        QVERIFY(writeFile(m_path, R"({"flag": 1, "number": 1.5, "text": null})"));
        const GlobalSettings settings = open();
        QCOMPARE(settings.fileStatus(), JsonFileStatus::Ok);
        for (const SettingDeclaration &declaration : m_declarations) {
            QVERIFY(settings.value(declaration.key) == declaration.defaultValue);
            QVERIFY(settings.source(declaration.key) == SettingSource::Default);
        }
    }

    void unknownKeysInTheFileArePreserved()
    {
        QVERIFY(writeFile(m_path, R"({"later": {"a": [1, 2]}, "text": "old"})"));
        GlobalSettings settings = open();
        QCOMPARE(settings.setValue(m_text, u"new"_s), SetSettingResult::Stored);
        const QJsonObject expected =
                QJsonDocument::fromJson(R"({"later": {"a": [1, 2]}, "text": "new"})").object();
        QCOMPARE(onDisk(), expected);
    }

    void invalidFileIsKeptUntilReset()
    {
        const QByteArray damaged = R"({"text": "stored")";
        QVERIFY(writeFile(m_path, damaged));
        GlobalSettings settings = open();
        QCOMPARE(settings.fileStatus(), JsonFileStatus::Invalid);
        QVERIFY(settings.value(m_text) == SettingValue(u"default"_s));
        QCOMPARE(settings.setValue(m_text, u"new"_s), SetSettingResult::FileNotUsable);
        QVERIFY(settings.value(m_text) == SettingValue(u"default"_s));
        QCOMPARE(readFile(m_path), damaged);

        QVERIFY(settings.reset());
        QCOMPARE(settings.fileStatus(), JsonFileStatus::Ok);
        QCOMPARE(settings.setValue(m_text, u"new"_s), SetSettingResult::Stored);
        QVERIFY(open().value(m_text) == SettingValue(u"new"_s));
    }

    void failedWriteChangesNothing()
    {
        QVERIFY(writeFile(m_path, "{}"));
        GlobalSettings settings(m_declarations, m_path + u"/below-a-file.json"_s, m_noParent);
        QCOMPARE(settings.setValue(m_text, u"new"_s), SetSettingResult::WriteFailed);
        QVERIFY(settings.value(m_text) == SettingValue(u"default"_s));
        QVERIFY(settings.source(m_text) == SettingSource::Default);
    }
};

QTEST_GUILESS_MAIN(TestGlobalSettings)
#include "tst_globalsettings.moc"
