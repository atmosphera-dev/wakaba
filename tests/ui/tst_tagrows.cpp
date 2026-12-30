// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "tagrows.h"

#include <QAbstractItemModelTester>
#include <QStandardItemModel>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestTagRows : public QObject
{
    Q_OBJECT

private:
    static constexpr int SpansRole = Qt::UserRole + 3;

    static QVariantList line(const QString &kind, const QString &text)
    {
        return {QVariantMap{{u"kind"_s, kind}, {u"text"_s, text}},
                QVariantMap{{u"kind"_s, u"text"_s}, {u"text"_s, u"more"_s}}};
    }

private slots:
    void names_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("tag");
        QTest::newRow("whole") << u"<h1>"_s << u"<h1>"_s;
        QTest::newRow("with attributes") << u"<h1 id="_s << u"<h1>"_s;
        QTest::newRow("only its start") << u"<yt-img-shadow"_s << u"<yt-img-shadow>"_s;
        QTest::newRow("closed at once") << u"<br/>"_s << u"<br>"_s;
        QTest::newRow("closing") << u"</h1>"_s << QString();
        QTest::newRow("comment") << u"<!-- a -->"_s << QString();
        QTest::newRow("text") << u"a < b"_s << QString();
        QTest::newRow("nothing") << u"<"_s << QString();
    }
    void names()
    {
        QFETCH(QString, text);
        QTEST(tagIn(text), "tag");
    }

    void rows()
    {
        QStandardItemModel source;
        source.setItemRoleNames({{SpansRole, "spans"}});
        for (const auto &[kind, text] :
             {std::pair(u"tag"_s, u"<body>"_s), std::pair(u"fold"_s, u"+ Show 3 links"_s),
              std::pair(u"tag"_s, u"<p"_s), std::pair(u"text"_s, u"<b>"_s),
              std::pair(u"tag"_s, u"</body>"_s)}) {
            auto *item = new QStandardItem;
            item->setData(line(kind, text), SpansRole);
            source.appendRow(item);
        }
        TagRows tags;
        const QAbstractItemModelTester tester(
                &tags, QAbstractItemModelTester::FailureReportingMode::QtTest);
        QCOMPARE(tags.fromSource(0), -1);
        tags.setSourceModel(&source);
        const auto shown = [&] {
            QStringList names;
            for (int row = 0; row < tags.rowCount(); ++row)
                names << tags.index(row, 0).data(TagRows::TagRole).toString();
            return names;
        };
        QCOMPARE(shown(), QStringList({u"<body>"_s, u"<p>"_s}));
        QCOMPARE(tags.fromSource(2), 1);
        QCOMPARE(tags.fromSource(1), -1);
        QCOMPARE(tags.roleNames().value(TagRows::TagRole), "tag");
        QCOMPARE(tags.roleNames().value(SpansRole), "spans");
        // A fold that was opened.
        source.item(1)->setData(line(u"tag"_s, u"<nav>"_s), SpansRole);
        QCOMPARE(shown(), QStringList({u"<body>"_s, u"<nav>"_s, u"<p>"_s}));
    }
};

QTEST_MAIN(TestTagRows)

#include "tst_tagrows.moc"
