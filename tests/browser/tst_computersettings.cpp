// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "computersettings.h"
#include "profileicons.h"

#include "testfiles.h"

#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

bool isIcon(const QString &id)
{
    return QStringList{u"no-profile"_s, u"guest"_s, u"rabbit"_s, u"rocket"_s}.contains(id);
}

} // namespace

class TestComputerSettings : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<QTemporaryDir> m_folder;
    QString m_path;

    QJsonObject stored() const { return QJsonDocument::fromJson(readFile(m_path)).object(); }

private slots:
    void init()
    {
        m_folder = std::make_unique<QTemporaryDir>();
        // The first start has no folder for it yet.
        m_path = m_folder->filePath(u"wakaba/settings.json"_s);
    }

    // AXIOMS 3: nothing is written that nobody has picked.
    void storesNothingByItself()
    {
        {
            ComputerSettings settings(m_path, isIcon);
            QCOMPARE(settings.noProfileIcon(), u"no-profile"_s);
            QCOMPARE(settings.guestIcon(), u"guest"_s);
            QVERIFY(settings.showSource());
            QVERIFY(settings.iconProblem().isEmpty() && settings.sourceProblem().isEmpty());
        }
        QVERIFY(QDir(m_folder->path()).isEmpty());
    }

    void keepsOnlyWhatWasPicked()
    {
        {
            ComputerSettings settings(m_path, isIcon);
            QSignalSpy changed(&settings, &ComputerSettings::changed);
            settings.pickGuestIcon(u"rabbit"_s);
            QCOMPARE(changed.size(), 1);
            QCOMPARE(settings.guestIcon(), u"rabbit"_s);
            QCOMPARE(settings.noProfileIcon(), u"no-profile"_s);
            QCOMPARE(stored(), QJsonObject({{u"guestIcon"_s, u"rabbit"_s}}));
            settings.setShowSource(false);
            settings.pickNoProfileIcon(u"rocket"_s);
            QCOMPARE(changed.size(), 3);
        }
        const ComputerSettings again(m_path, isIcon);
        QCOMPARE(again.guestIcon(), u"rabbit"_s);
        QCOMPARE(again.noProfileIcon(), u"rocket"_s);
        QVERIFY(!again.showSource());
        QCOMPARE(stored().size(), 3);
    }

    void onlyKnownIconsCanBePicked()
    {
        ComputerSettings settings(m_path, isIcon);
        QSignalSpy changed(&settings, &ComputerSettings::changed);
        settings.pickGuestIcon(u"../../secret"_s);
        settings.pickNoProfileIcon(u"dragon"_s);
        QCOMPARE(changed.size(), 0);
        QVERIFY(!QFile::exists(m_path));
    }

    // One from a later Wakaba is not lost by using this one.
    void unknownStoredIconIsKept()
    {
        QVERIFY(QDir().mkpath(QFileInfo(m_path).path()));
        QVERIFY(writeFile(m_path, R"({"guestIcon":"dragon","noProfileIcon":7,"later":true})"));
        ComputerSettings settings(m_path, isIcon);
        QCOMPARE(settings.guestIcon(), u"guest"_s);
        QCOMPARE(settings.noProfileIcon(), u"no-profile"_s);
        settings.setShowSource(false);
        QCOMPARE(stored().value(u"guestIcon"_s), u"dragon"_s);
        QCOMPARE(stored().value(u"later"_s), true);
        settings.pickGuestIcon(u"rabbit"_s);
        QCOMPARE(settings.guestIcon(), u"rabbit"_s);
    }

    // What was the usual icon before is no choice, unless somebody has picked it.
    void iconsOfAnEarlierVersion()
    {
        QVERIFY(QDir().mkpath(QFileInfo(m_path).path()));
        QVERIFY(writeFile(m_path, R"({"showSource":false})"));
        {
            const ComputerSettings settings(m_path, isIcon);
            QCOMPARE(settings.noProfileIcon(), u"no-profile"_s);
            QCOMPARE(settings.guestIcon(), u"guest"_s);
        }
        QVERIFY(writeFile(m_path, R"({"guestIcon":"rabbit"})"));
        const ComputerSettings settings(m_path, isIcon);
        QCOMPARE(settings.noProfileIcon(), u"no-profile"_s);
        QCOMPARE(settings.guestIcon(), u"rabbit"_s);
    }

    void backToTheUsualIcon()
    {
        {
            ComputerSettings settings(m_path, isIcon);
            settings.pickGuestIcon(u"rabbit"_s);
            settings.pickNoProfileIcon(u"rocket"_s);
            settings.pickGuestColor(u"mint"_s);
            QSignalSpy changed(&settings, &ComputerSettings::changed);
            settings.pickGuestIcon({});
            QCOMPARE(changed.size(), 1);
            QVERIFY(settings.iconProblem().isEmpty());
            QCOMPARE(settings.guestIcon(), u"guest"_s);
            settings.pickNoProfileIcon({});
            QCOMPARE(settings.noProfileIcon(), u"no-profile"_s);
            QCOMPARE(settings.guestColor(), u"mint"_s);
        }
        const ComputerSettings again(m_path, isIcon);
        QCOMPARE(again.guestIcon(), u"guest"_s);
        QCOMPARE(again.noProfileIcon(), u"no-profile"_s);
        // An earlier version doesn't know the names of the new pictures. It shows its own usual
        // ones for what is no name of an icon.
        QCOMPARE(stored().value(u"guestIcon"_s), QString());
        QCOMPARE(stored().value(u"noProfileIcon"_s), QString());
        const ProfileIcons book;
        QVERIFY(!book.picture(u"bunny"_s, 64).isEmpty());
        QVERIFY(book.picture({}, 64).isEmpty());
    }

    void colors()
    {
        {
            ComputerSettings settings(m_path, isIcon);
            QVERIFY(settings.noProfileColor().isEmpty() && settings.guestColor().isEmpty());
            QSignalSpy changed(&settings, &ComputerSettings::changed);
            settings.pickGuestColor(u"mint"_s);
            settings.pickNoProfileColor(u"rose"_s);
            QCOMPARE(changed.size(), 2);
            QVERIFY(settings.colorProblem().isEmpty());
        }
        {
            ComputerSettings settings(m_path, isIcon);
            QCOMPARE(settings.guestColor(), u"mint"_s);
            QCOMPARE(settings.noProfileColor(), u"rose"_s);
            // Another icon keeps the color, and the other way round.
            settings.pickGuestIcon(u"rabbit"_s);
            QCOMPARE(settings.guestColor(), u"mint"_s);
            settings.pickGuestColor({});
            QCOMPARE(settings.guestIcon(), u"rabbit"_s);
        }
        QVERIFY(ComputerSettings(m_path, isIcon).guestColor().isEmpty());
        // One from a later Wakaba stays.
        QVERIFY(writeFile(m_path, R"({"guestColor":"plaid","noProfileColor":7})"));
        ComputerSettings settings(m_path, isIcon);
        QCOMPARE(settings.guestColor(), u"plaid"_s);
        QVERIFY(settings.noProfileColor().isEmpty());
        settings.setShowSource(false);
        QCOMPARE(stored().value(u"guestColor"_s), u"plaid"_s);
    }

    void colorThatCouldNotBeSaved()
    {
        QVERIFY(QDir().mkpath(m_path));
        ComputerSettings settings(m_path, isIcon);
        settings.pickGuestColor(u"mint"_s);
        QVERIFY(!settings.colorProblem().isEmpty());
        QVERIFY(settings.iconProblem().isEmpty());
        QVERIFY(settings.guestColor().isEmpty());
    }

    // Wakaba can run twice.
    void anotherProgramsChoiceSurvives()
    {
        ComputerSettings first(m_path, isIcon);
        ComputerSettings second(m_path, isIcon);
        first.pickGuestIcon(u"rabbit"_s);
        second.pickNoProfileIcon(u"rocket"_s);
        QCOMPARE(second.guestIcon(), u"rabbit"_s);
        QCOMPARE(stored().size(), 2);
    }

    void damagedFileIsStartedAnew()
    {
        QVERIFY(QDir().mkpath(QFileInfo(m_path).path()));
        QVERIFY(writeFile(m_path, "not a settings file"));
        ComputerSettings settings(m_path, isIcon);
        QCOMPARE(settings.guestIcon(), u"guest"_s);
        QVERIFY(settings.showSource());
        // Not before somebody picks something.
        QCOMPARE(readFile(m_path), "not a settings file");
        settings.pickGuestIcon(u"rabbit"_s);
        QVERIFY(settings.iconProblem().isEmpty());
        QCOMPARE(settings.guestIcon(), u"rabbit"_s);
        QCOMPARE(stored(), QJsonObject({{u"guestIcon"_s, u"rabbit"_s}}));
    }

    void saysWhenItCouldNotBeSaved()
    {
        // A folder where the file should be: not damaged, but no place to write either.
        QVERIFY(QDir().mkpath(m_path));
        ComputerSettings settings(m_path, isIcon);
        settings.pickGuestIcon(u"rabbit"_s);
        QVERIFY(!settings.iconProblem().isEmpty());
        QVERIFY(settings.sourceProblem().isEmpty());
        // It shows what is true.
        QCOMPARE(settings.guestIcon(), u"guest"_s);
        settings.setShowSource(false);
        QVERIFY(!settings.sourceProblem().isEmpty());
        QVERIFY(settings.showSource());
        QVERIFY(QDir().rmdir(m_path));
        settings.pickGuestIcon(u"rabbit"_s);
        QVERIFY(settings.iconProblem().isEmpty());
        QCOMPARE(settings.guestIcon(), u"rabbit"_s);
    }
};

QTEST_GUILESS_MAIN(TestComputerSettings)
#include "tst_computersettings.moc"
