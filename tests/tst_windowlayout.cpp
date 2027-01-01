// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "testfiles.h"
#include "windowlayout.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QTemporaryDir>
#include <QTest>

#include <limits>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestWindowLayout : public QObject
{
    Q_OBJECT

private:
    const QUuid m_school{u"11111111-2222-4333-8444-555555555555"_s};
    const QUuid m_personal{u"aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee"_s};
    QTemporaryDir m_dir;
    QString m_path;

    WindowState profilesWindow() const
    {
        return {WindowKind::Profiles,
                QRect(10, 20, 800, 600),
                true,
                {m_school, m_personal},
                m_personal};
    }

    static WindowState plainWindow(WindowKind kind)
    {
        return {kind, QRect(-5, 0, 640, 480), false, {}, {}};
    }

    static QSet<QString> keysOf(const QJsonValue &json)
    {
        const QStringList keys = json.toObject().keys();
        return QSet<QString>(keys.begin(), keys.end());
    }

private slots:
    void initTestCase() { QVERIFY(m_dir.isValid()); }

    void init()
    {
        m_path = m_dir.filePath(u"windows.json"_s);
        QFile::remove(m_path);
    }

    void emptyWithoutAFile()
    {
        const WindowLayout layout(m_path);
        QCOMPARE(layout.fileStatus(), JsonFileStatus::Missing);
        QVERIFY(layout.windows().isEmpty());
        QVERIFY(!QFile::exists(m_path));
    }

    void windowsSurviveReopening()
    {
        WindowState nothingSelected = profilesWindow();
        nothingSelected.selectedProfile = {};
        WindowState noProfiles = nothingSelected;
        noProfiles.profiles.clear();
        const QList<WindowState> windows{
                profilesWindow(),
                plainWindow(WindowKind::Guest),
                plainWindow(WindowKind::Guest),
                plainWindow(WindowKind::NoProfile),
                nothingSelected,
                noProfiles,
        };
        {
            WindowLayout layout(m_path);
            QCOMPARE(layout.save(windows), WindowLayout::SaveResult::Saved);
            QVERIFY(layout.windows() == windows);
        }
        WindowLayout layout(m_path);
        QCOMPARE(layout.fileStatus(), JsonFileStatus::Ok);
        QVERIFY(layout.windows() == windows);

        QCOMPARE(layout.save({}), WindowLayout::SaveResult::Saved);
        QVERIFY(WindowLayout(m_path).windows().isEmpty());
    }

    void inclusiveEndpointsSurviveReopening()
    {
        constexpr int max = std::numeric_limits<int>::max();
        auto window = plainWindow(WindowKind::NoProfile);
        window.geometry = QRect(QPoint(max - 1, max - 1), QPoint(max, max));
        WindowLayout layout(m_path);
        QCOMPARE(layout.save({window}), WindowLayout::SaveResult::Saved);
        const WindowLayout reopened(m_path);
        QCOMPARE(reopened.fileStatus(), JsonFileStatus::Ok);
        QCOMPARE(reopened.windows(), QList<WindowState>{window});
    }

    // The file is not encrypted: anything added here must not reveal browsing.
    void writesExactlyTheseKeys()
    {
        WindowLayout layout(m_path);
        QCOMPARE(layout.save({profilesWindow(), plainWindow(WindowKind::Guest),
                              plainWindow(WindowKind::NoProfile)}),
                 WindowLayout::SaveResult::Saved);

        const QJsonObject json = QJsonDocument::fromJson(readFile(m_path)).object();
        QCOMPARE(keysOf(json), QSet<QString>({u"version"_s, u"windows"_s}));
        const QJsonArray windows = json["windows"_L1].toArray();
        QCOMPARE(windows.size(), 3);

        const QSet<QString> plainKeys{u"kind"_s, u"geometry"_s, u"maximized"_s};
        QCOMPARE(keysOf(windows.at(0)),
                 plainKeys + QSet<QString>({u"profiles"_s, u"selectedProfile"_s}));
        QCOMPARE(keysOf(windows.at(1)), plainKeys);
        QCOMPARE(keysOf(windows.at(2)), plainKeys);
        for (const QJsonValue window : windows) {
            QCOMPARE(keysOf(window["geometry"_L1]),
                     QSet<QString>({u"x"_s, u"y"_s, u"width"_s, u"height"_s}));
        }

        const QJsonArray ids{u"11111111-2222-4333-8444-555555555555"_s,
                             u"aaaaaaaa-bbbb-4ccc-8ddd-eeeeeeeeeeee"_s};
        QCOMPARE(windows.at(0)["profiles"_L1].toArray(), ids);
    }

    void refusesInvalidWindows_data()
    {
        QTest::addColumn<WindowState>("window");

        WindowState window = plainWindow(WindowKind::Guest);
        window.geometry = {};
        QTest::newRow("no geometry") << window;

        window = plainWindow(WindowKind::Guest);
        window.profiles = {m_school};
        QTest::newRow("guest with profiles") << window;

        window = plainWindow(WindowKind::NoProfile);
        window.selectedProfile = m_school;
        QTest::newRow("no profile with a selected one") << window;

        window = profilesWindow();
        window.selectedProfile = QUuid::createUuid();
        QTest::newRow("selected profile not in the list") << window;

        window = profilesWindow();
        window.profiles.append(m_school);
        QTest::newRow("profile listed twice") << window;

        window = profilesWindow();
        window.profiles.append(QUuid());
        QTest::newRow("null profile") << window;
    }

    void refusesInvalidWindows()
    {
        QFETCH(WindowState, window);
        QVERIFY(!isValidWindowState(window));
        WindowLayout layout(m_path);
        QCOMPARE(layout.save({profilesWindow(), window}), WindowLayout::SaveResult::InvalidWindow);
        QVERIFY(!QFile::exists(m_path));
    }

    void invalidFileIsKeptUntilReset_data()
    {
        QTest::addColumn<QByteArray>("bytes");

        // Valid as it is; the rows below break one thing in it each.
        const QByteArray valid = R"({"version": 1, "windows": [{"kind": "profiles",
            "geometry": {"x": 1, "y": 2, "width": 3, "height": 4}, "maximized": false,
            "profiles": ["11111111-2222-4333-8444-555555555555"],
            "selectedProfile": "11111111-2222-4333-8444-555555555555"}]})";
        const QString validPath = m_dir.filePath(u"valid.json"_s);
        QVERIFY(writeFile(validPath, valid));
        QCOMPARE(WindowLayout(validPath).windows().size(), 1);

        const auto broken = [&](const char *name, const char *before, const char *after) {
            QVERIFY2(valid.contains(before), name);
            QTest::newRow(name) << QByteArray(valid).replace(before, after);
        };
        QTest::newRow("not json") << QByteArray("hello");
        QTest::newRow("empty object") << QByteArray("{}");
        broken("later version", R"("version": 1)", R"("version": 2)");
        broken("windows missing", R"("windows")", R"("other")");
        broken("unknown kind", R"("kind": "profiles")", R"("kind": "other")");
        broken("geometry missing", R"("geometry")", R"("other")");
        broken("fractional geometry", R"("x": 1)", R"("x": 1.5)");
        broken("geometry out of range", R"("x": 1)", R"("x": 2147483647)");
        broken("empty geometry", R"("width": 3)", R"("width": 0)");
        broken("maximized is not a flag", "false", "0");
        broken("profiles missing", R"("profiles":)", R"("other":)");
        broken("profile is not an id", R"(["11111111-2222-4333-8444-555555555555"])",
               R"(["School"])");
        broken("selected profile not listed", R"("selectedProfile": "1)",
               R"("selectedProfile": "2)");
        broken("selected profile is not an id", R"("selectedProfile": "11111111-)",
               R"("selectedProfile": "School-)");
    }

    void invalidFileIsKeptUntilReset()
    {
        QFETCH(QByteArray, bytes);
        QVERIFY(writeFile(m_path, bytes));
        WindowLayout layout(m_path);
        QCOMPARE(layout.fileStatus(), JsonFileStatus::Invalid);
        QVERIFY(layout.windows().isEmpty());
        QCOMPARE(layout.save({profilesWindow()}), WindowLayout::SaveResult::FileNotUsable);
        QCOMPARE(readFile(m_path), bytes);

        QVERIFY(layout.reset());
        QCOMPARE(layout.fileStatus(), JsonFileStatus::Ok);
        QVERIFY(layout.windows().isEmpty());
        QCOMPARE(layout.save({profilesWindow()}), WindowLayout::SaveResult::Saved);
        QCOMPARE(WindowLayout(m_path).windows().size(), 1);
    }

    void failedWriteIsReported()
    {
        QVERIFY(writeFile(m_path, "{}"));
        WindowLayout layout(m_path + u"/below-a-file.json"_s);
        QCOMPARE(layout.save({profilesWindow()}), WindowLayout::SaveResult::WriteFailed);
        QVERIFY(layout.windows().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestWindowLayout)
#include "tst_windowlayout.moc"
