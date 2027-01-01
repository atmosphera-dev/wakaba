// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "place.h"

#include "profileregistry.h"
#include "../removeprofile.h"

#include <QDir>
#include <QTemporaryDir>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestPlace : public QObject
{
    Q_OBJECT

private slots:
    void ids()
    {
        const Place profile{EntryKind::Profile, QUuid::createUuid()};
        for (const Place &place : {Place{EntryKind::NoProfile}, Place{EntryKind::Guest}, profile})
            QCOMPARE(placeFrom(idOf(place)), std::optional(place));
        QCOMPARE(idOf({EntryKind::NoProfile}), u"none"_s);
        QCOMPARE(idOf({EntryKind::Guest}), u"guest"_s);
        for (const QString &wrong :
             {QString(), u"Guest"_s, u"Volcano"_s, profile.profile.toString(), QUuid().toString()})
            QVERIFY(!placeFrom(wrong));
    }

    void onlyWhatExists()
    {
        const QTemporaryDir folder;
        QVERIFY(folder.isValid());
        ProfileRegistry registry(folder.path());
        const auto id = registry.prepareNew();
        QVERIFY(id);
        const QString place = idOf({EntryKind::Profile, *id});
        QVERIFY(!placeIn(registry, place));
        QVERIFY(QDir().mkpath(registry.folderOf(*id)));
        QCOMPARE(registry.add(*id, u"Volcano"_s), RegistryResult::Done);
        QVERIFY(placeIn(registry, place));
        // The same one under another name.
        QCOMPARE(registry.setHandle(*id, u"Krakatoa"_s), RegistryResult::Done);
        QCOMPARE(placeIn(registry, place)->profile, *id);
        QCOMPARE(removeProfile(registry, *id), RegistryResult::Done);
        QVERIFY(!placeIn(registry, place));
        QVERIFY(placeIn(registry, u"none"_s));
        QVERIFY(placeIn(registry, u"guest"_s));
    }
};

QTEST_GUILESS_MAIN(TestPlace)
#include "tst_place.moc"
