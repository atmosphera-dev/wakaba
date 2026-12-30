// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sourcemodel.h"

#include "fakepage.h"
#include "sourcetext.h"

#include <QAbstractItemModelTester>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QSet>
#include <QSignalSpy>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

namespace {

// Knows only what the model announces, as a view does.
class Mirror : public QObject
{
public:
    explicit Mirror(const QAbstractItemModel *model) : m_model(model), m_roles(model->roleNames())
    {
        readAll();
        connect(model, &QAbstractItemModel::modelReset, this, &Mirror::readAll);
        connect(model, &QAbstractItemModel::rowsInserted, this,
                [this](const QModelIndex &, int first, int last) {
                    for (int row = first; row <= last; ++row)
                        rows.insert(row, read(row, m_roles.keys()));
                });
        connect(model, &QAbstractItemModel::rowsRemoved, this,
                [this](const QModelIndex &, int first, int last) {
                    rows.remove(first, last - first + 1);
                });
        connect(model, &QAbstractItemModel::dataChanged, this,
                [this](const QModelIndex &first, const QModelIndex &last, const QList<int> &roles) {
                    for (int row = first.row(); row <= last.row(); ++row)
                        rows[row].insert(read(row, roles));
                });
    }

    bool isCurrent() const
    {
        if (rows.size() != m_model->rowCount())
            return false;
        for (int row = 0; row < rows.size(); ++row) {
            if (rows.at(row) != read(row, m_roles.keys()))
                return false;
        }
        return true;
    }

    QList<QHash<int, QVariant>> rows;

private:
    QHash<int, QVariant> read(int row, const QList<int> &roles) const
    {
        QHash<int, QVariant> values;
        for (const int role : roles)
            values.insert(role, m_model->index(row, 0).data(role));
        return values;
    }
    void readAll()
    {
        rows.clear();
        for (int row = 0; row < m_model->rowCount(); ++row)
            rows.append(read(row, m_roles.keys()));
    }

    const QAbstractItemModel *m_model;
    QHash<int, QByteArray> m_roles;
};

// A page, and the model that follows it.
struct Followed
{
    explicit Followed(const QString &html) : page(html)
    {
        QObject::connect(&tree, &DomTree::childrenNeeded, &tree,
                         [this](int nodeId) { needed.append(nodeId); });
        tree.setDocument(page.document());
    }
    static QString bodyOf(const QString &body)
    {
        return u"<!DOCTYPE html><html><head><title>T</title></head><body>"_s + body
                + u"</body></html>"_s;
    }

    void send(const FakePage::Event &event) { tree.handleEvent(event.method, event.params); }
    void send(const QList<FakePage::Event> &events)
    {
        for (const FakePage::Event &event : events)
            send(event);
    }
    // Answers what the tree asked for.
    void answer()
    {
        while (!needed.isEmpty()) {
            const int id = needed.takeFirst();
            if (page.node(id))
                send(page.children(id));
        }
    }

    int id(const QString &name) const { return page.find(name); }
    QString text() const { return sourceText(model.rows()); }
    void toggle(int nodeId, FoldKind kind) { model.toggleFold(foldIdOf(nodeId, kind)); }

    // Whether the model is what it would be if it were built now.
    bool isCurrent() const
    {
        DomTree fresh;
        fresh.setDocument(page.document());
        return tree == fresh && model.rows() == SourceWriter(fresh, model.state()).all();
    }

    FakePage page;
    DomTree tree;
    QList<int> needed;
    SourceModel model{&tree};
    QAbstractItemModelTester tester{&model, QAbstractItemModelTester::FailureReportingMode::QtTest};
    Mirror mirror{&model};
};

// The rows announced by one kind of signal, as "first-last".
QStringList announced(const QSignalSpy &spy)
{
    QStringList list;
    for (const QList<QVariant> &call : spy)
        list.append(u"%1-%2"_s.arg(call.at(1).toInt()).arg(call.at(2).toInt()));
    return list;
}

} // namespace

class TestSourceModel : public QObject
{
    Q_OBJECT

private slots:
    void roles()
    {
        DomTree tree;
        const SourceModel model(&tree);
        const QHash<int, QByteArray> expected{
                {SourceModel::NodeIdRole, "nodeId"}, {SourceModel::IndentRole, "indent"},
                {SourceModel::SpansRole, "spans"},   {SourceModel::FoldIdRole, "foldId"},
                {SourceModel::FoldedRole, "folded"}, {SourceModel::ChangedRole, "changed"},
                {SourceModel::RemarkRole, "remark"}, {SourceModel::ReplacedRole, "replaced"},
        };
        QCOMPARE(model.roleNames(), expected);
        QCOMPARE(model.rowCount(), 0);
        QCOMPARE(model.firstRow(1), -1);
    }

    void values()
    {
        const Followed f(Followed::bodyOf(u"<h1 id='x' style='color: red'>Hi</h1>"_s));
        const QModelIndex row = f.model.index(2);
        QCOMPARE(row.data(SourceModel::NodeIdRole).toInt(), f.id(u"h1"_s));
        QCOMPARE(row.data(SourceModel::IndentRole).toInt(), 1);
        QCOMPARE(row.data(SourceModel::FoldIdRole).toInt(),
                 foldIdOf(f.id(u"h1"_s), FoldKind::Attributes));
        QCOMPARE(row.data(SourceModel::FoldedRole).toBool(), true);
        QCOMPARE(row.data(SourceModel::ChangedRole).toBool(), false);
        const auto span = [](const QString &kind, const QString &text) {
            return QVariantMap{{u"kind"_s, kind}, {u"text"_s, text}};
        };
        const QVariantList spans{
                span(u"tag"_s, u"<h1"_s),
                span(u"attribute"_s, u" style=\"color: red\""_s),
                span(u"tag"_s, u" "_s),
                span(u"fold"_s, u"+1"_s),
                span(u"tag"_s, u">"_s),
                QVariantMap{{u"kind"_s, u"text"_s},
                            {u"text"_s, u"Hi"_s},
                            {u"node"_s, f.page.findText(u"Hi"_s)},
                            {u"attribute"_s, QString()},
                            {u"start"_s, 0},
                            {u"wrong"_s, false}},
                span(u"tag"_s, u"</h1>"_s),
        };
        QCOMPARE(row.data(SourceModel::SpansRole).toList(), spans);
        QCOMPARE(f.model.index(1).data(SourceModel::FoldIdRole).toInt(), 0);
    }

    void insertsOnlyTheNewRows()
    {
        Followed f(Followed::bodyOf(u"<ul><li>a</li><li>b</li></ul>"_s));
        QSignalSpy inserted(&f.model, &SourceModel::rowsInserted);
        QSignalSpy removed(&f.model, &SourceModel::rowsRemoved);
        QSignalSpy changed(&f.model, &SourceModel::dataChanged);
        QSignalSpy reset(&f.model, &SourceModel::modelReset);
        const int list = f.id(u"ul"_s);

        f.send(f.page.insert(list, 1, u"<li><b>n</b>!</li>"_s));
        QCOMPARE(announced(inserted), QStringList({u"4-7"_s}));
        QCOMPARE(f.text(),
                 u"[+ Show <head> page information]\n<body>\n  <ul>\n    <li>a</li>\n    <li>\n"
                 "      <b>n</b>\n      !\n    </li>\n    <li>b</li>\n  </ul>\n</body>\n"_s);

        f.send(f.page.remove(f.page.node(list)->children.at(1)->id));
        QCOMPARE(announced(removed), QStringList({u"4-7"_s}));
        QCOMPARE(changed.count(), 0);
        QCOMPARE(reset.count(), 0);
        QVERIFY(f.isCurrent());
        QVERIFY(f.mirror.isCurrent());
    }

    void anElementOpensUpAndCloses()
    {
        Followed f(Followed::bodyOf(u"<p>a</p><p>b</p>"_s));
        const int p = f.id(u"p"_s);
        QSignalSpy inserted(&f.model, &SourceModel::rowsInserted);
        f.send(f.page.insert(p, 1, u"<b>x</b>"_s));
        QCOMPARE(announced(inserted), QStringList({u"3-5"_s}));
        QVERIFY(f.isCurrent() && f.mirror.isCurrent());

        QSignalSpy removed(&f.model, &SourceModel::rowsRemoved);
        f.send(f.page.remove(f.id(u"b"_s)));
        QCOMPARE(announced(removed), QStringList({u"3-5"_s}));
        QVERIFY(f.isCurrent() && f.mirror.isCurrent());
    }

    void attributeChangesOneRow()
    {
        Followed f(FakePage::read(QFINDTESTDATA("pages/volcano.html")));
        const int h1 = f.id(u"h1"_s);
        QSignalSpy changed(&f.model, &SourceModel::dataChanged);
        QSignalSpy inserted(&f.model, &SourceModel::rowsInserted);
        f.send(f.page.setAttribute(h1, u"style"_s, u"font-size: 76px;"_s));
        f.model.setChanged(h1, true);
        QCOMPARE(sourceText({f.model.rows().at(4)}),
                 u"    <h1 style=\"font-size: 76px;\">How volcanoes form</h1>\n"_s);

        QCOMPARE(changed.count(), 2);
        for (const QList<QVariant> &call : changed) {
            QCOMPARE(call.at(0).toModelIndex().row(), 4);
            QCOMPARE(call.at(1).toModelIndex().row(), 4);
        }
        QCOMPARE(changed.at(0).at(2).value<QList<int>>(), QList<int>({SourceModel::SpansRole}));
        QCOMPARE(changed.at(1).at(2).value<QList<int>>(), QList<int>({SourceModel::ChangedRole}));
        QCOMPARE(inserted.count(), 0);

        f.model.setChanged(h1, false);
        f.send(f.page.removeAttribute(h1, u"style"_s));
        QCOMPARE(f.model.index(4).data(SourceModel::ChangedRole).toBool(), false);
        QVERIFY(f.isCurrent() && f.mirror.isCurrent());
    }

    void textChanges()
    {
        Followed f(Followed::bodyOf(u"<h1>a</h1><p>b<i>c</i></p>"_s));
        QSignalSpy changed(&f.model, &SourceModel::dataChanged);
        f.send(f.page.setText(f.page.findText(u"a"_s), u"new"_s));
        f.send(f.page.setText(f.page.findText(u"b"_s), u"other"_s));
        QCOMPARE(changed.count(), 2);
        QVERIFY(f.isCurrent() && f.mirror.isCurrent());
        // Text that turns into spaces between tags has no row.
        f.send(f.page.setText(f.page.findText(u"other"_s), u" "_s));
        QVERIFY(f.isCurrent() && f.mirror.isCurrent());
        QCOMPARE(f.model.rowCount(), 7);
    }

    void hiddenChangesAnnounceNothing()
    {
        Followed f(Followed::bodyOf(u"<svg><g><path d='M0'/></g></svg><p>a</p>"_s));
        QSignalSpy changed(&f.model, &SourceModel::dataChanged);
        QSignalSpy inserted(&f.model, &SourceModel::rowsInserted);
        QSignalSpy removed(&f.model, &SourceModel::rowsRemoved);
        f.send(f.page.setAttribute(f.id(u"path"_s), u"d"_s, u"M1"_s));
        f.send(f.page.insert(f.id(u"g"_s), 1, u"<circle/>"_s));
        f.send(f.page.remove(f.id(u"path"_s)));
        QCOMPARE(changed.count() + inserted.count() + removed.count(), 0);
        QVERIFY(f.isCurrent());
    }

    void foldsOpenAndClose()
    {
        Followed f(FakePage::read(QFINDTESTDATA("pages/volcano.html")));
        const QString closed = f.text();
        const int count = f.model.rowCount();
        const int svg = f.id(u"svg"_s);
        QSignalSpy inserted(&f.model, &SourceModel::rowsInserted);
        QSignalSpy removed(&f.model, &SourceModel::rowsRemoved);

        const int row = f.model.firstRow(svg);
        const int fold = f.model.index(row).data(SourceModel::FoldIdRole).toInt();
        f.model.toggleFold(fold);
        QCOMPARE(inserted.count(), 1);
        QCOMPARE(f.model.index(row).data(SourceModel::FoldedRole).toBool(), false);
        QCOMPARE(f.model.index(row).data(SourceModel::FoldIdRole).toInt(), fold);
        QVERIFY(f.isCurrent() && f.mirror.isCurrent());

        f.model.toggleFold(fold);
        QCOMPARE(removed.count(), 1);
        QCOMPARE(f.model.rowCount(), count);
        QCOMPARE(f.text(), closed);
        QVERIFY(f.mirror.isCurrent());
    }

    void openFoldsStayOpen()
    {
        Followed f(Followed::bodyOf(u"<div><div><svg id='s'><g/></svg></div></div>"
                                    "<p id='t'>a</p>"_s));
        const int svg = f.id(u"svg"_s);
        const int outer = f.id(u"div"_s);
        f.toggle(svg, FoldKind::Contents);
        f.toggle(f.id(u"p"_s), FoldKind::Attributes);
        f.toggle(outer, FoldKind::Wrapper);
        QCOMPARE(f.model.rows().at(2).spans.first().text, u"- Hide 2 <div> around this"_s);

        // The outer <div> is no wrapper for a while.
        const int body = f.id(u"body"_s);
        f.send(f.page.insert(outer, 1, u"<b>x</b>"_s));
        f.send(f.page.insert(svg, 1, u"<g/>"_s));
        f.send(f.page.insert(body, 0, u"<div><p>closed</p></div>"_s));
        QVERIFY(f.isCurrent() && f.mirror.isCurrent());
        QVERIFY(f.text().contains(u"<svg id=\"s\">\n"_s));
        QVERIFY(f.text().contains(u"<p id=\"t\" [-1]>a</p>"_s));
        f.send(f.page.remove(f.id(u"b"_s)));
        QVERIFY(f.isCurrent() && f.mirror.isCurrent());
        QVERIFY(f.text().contains(u"- Hide 2 <div> around this"_s));
        QVERIFY(f.text().contains(u"+ Show <div> around this"_s));
    }

    void openAround()
    {
        Followed f(Followed::bodyOf(u"<div id='a'><div><p>a</p></div></div><h1>b</h1>"
                                    "<svg><g><path/></g></svg>"_s));
        const QString closed = f.text();
        // These have lines of their own.
        f.model.openAround(f.id(u"h1"_s));
        f.model.openAround(f.id(u"p"_s));
        f.model.openAround(f.id(u"svg"_s));
        f.model.openAround(0);
        f.model.openAround(99999);
        QCOMPARE(f.text(), closed);

        const int inner = f.page.find(u"div"_s);
        f.model.openAround(inner);
        QVERIFY(f.text().contains(u"- Hide 2 <div> around this"_s));
        QVERIFY(f.model.firstRow(inner) >= 0);
        f.model.openAround(f.id(u"path"_s));
        QVERIFY(f.text().contains(u"<path"_s));
        const QString open = f.text();
        f.model.openAround(inner);
        f.model.openAround(f.id(u"path"_s));
        QCOMPARE(f.text(), open);
        QVERIFY(f.isCurrent() && f.mirror.isCurrent());
    }

    void closingWrappersClosesAllOfThem()
    {
        Followed f(Followed::bodyOf(u"<div><div><p>a</p></div></div>"_s));
        const QString closed = f.text();
        const int outer = f.id(u"div"_s);
        f.toggle(outer, FoldKind::Wrapper);
        QCOMPARE(f.model.rowCount(), 9);
        f.toggle(outer, FoldKind::Wrapper);
        QCOMPARE(f.text(), closed);
        QVERIFY(f.mirror.isCurrent());
    }

    void unknownFoldsAndNodes()
    {
        Followed f(Followed::bodyOf(u"<p>a</p>"_s));
        const QString before = f.text();
        for (const int fold : {0, -1, -4, 1, 999999, foldIdOf(f.id(u"p"_s), FoldKind::Contents),
                               foldIdOf(f.id(u"p"_s), FoldKind::Wrapper),
                               foldIdOf(f.id(u"p"_s), FoldKind::Missing)}) {
            f.model.toggleFold(fold);
        }
        f.model.setChanged(999, true);
        f.model.setChanged(f.page.findText(u"a"_s), true);
        QCOMPARE(f.text(), before);
        QVERIFY(f.model.state().open.isEmpty());
        QVERIFY(f.model.state().changed.isEmpty());
        for (const int node : {0, -1, 999}) {
            QCOMPARE(f.model.firstRow(node), -1);
            QCOMPARE(f.model.lastRow(node), -1);
        }
    }

    void removedNodesAreForgotten()
    {
        Followed f(Followed::bodyOf(u"<svg class='a'/><p>a</p>"_s));
        const int svg = f.id(u"svg"_s);
        f.toggle(svg, FoldKind::Contents);
        f.toggle(svg, FoldKind::Attributes);
        f.model.setChanged(svg, true);
        f.send(f.page.remove(svg));
        QVERIFY(f.model.state().open.isEmpty());
        QVERIFY(f.model.state().changed.isEmpty());
    }

    void changedWrapperLeavesItsFold()
    {
        Followed f(Followed::bodyOf(u"<div><div><div><p>a</p></div></div></div>"_s));
        const QString before = f.text();
        const int middle = f.page.node(f.id(u"div"_s))->children.front()->id;
        QCOMPARE(f.model.firstRow(middle), 2);
        f.model.setChanged(middle, true);
        QVERIFY(f.isCurrent() && f.mirror.isCurrent());
        QCOMPARE(f.model.firstRow(middle), 3);
        QCOMPARE(sourceText({f.model.rows().at(3)}), u"  <div>\n"_s);
        QCOMPARE(f.model.index(3).data(SourceModel::ChangedRole).toBool(), true);
        f.model.setChanged(middle, false);
        QCOMPARE(f.text(), before);
        QVERIFY(f.mirror.isCurrent());
    }

    void verbatimDescendantsKeepTheirChangeMarkers()
    {
        Followed f(Followed::bodyOf(u"<pre>a\n<b>b\nc</b>\nd</pre>"_s));
        const int bold = f.id(u"b"_s);
        f.model.setChanged(bold, true);
        for (int row = 0; row < f.model.rowCount(); ++row)
            QCOMPARE(f.model.index(row).data(SourceModel::ChangedRole).toBool(),
                     row >= f.model.firstRow(bold) && row <= f.model.lastRow(bold));
        f.model.setChanged(bold, false);
        for (int row = 0; row < f.model.rowCount(); ++row)
            QVERIFY(!f.model.index(row).data(SourceModel::ChangedRole).toBool());
        QVERIFY(f.mirror.isCurrent());
    }

    void ranges_data()
    {
        QTest::addColumn<QString>("html");
        QTest::addColumn<QString>("find");
        QTest::addColumn<int>("first");
        QTest::addColumn<int>("last");

        // Row 0 is the head and row 1 is <body>.
        QTest::newRow("one line") << u"<p>a</p><h1>b</h1>"_s << u"h1"_s << 3 << 3;
        QTest::newRow("several lines") << u"<ul><li>a</li><li>b</li></ul>"_s << u"ul"_s << 2 << 5;
        QTest::newRow("body") << u"<p>a</p>"_s << u"body"_s << 1 << 3;
        QTest::newRow("the whole page") << u"<p>a</p>"_s << u"html"_s << 0 << 3;
        QTest::newRow("in the closed head") << u"<p>a</p>"_s << u"title"_s << 0 << 0;
        QTest::newRow("in a closed picture") << u"<svg><g><a/></g></svg>"_s << u"a"_s << 2 << 2;
        QTest::newRow("text in one line") << u"<h1>b</h1>"_s << u"#b"_s << 2 << 2;
        QTest::newRow("text with a line") << u"<p>b<i>c</i></p>"_s << u"#b"_s << 3 << 3;
        QTest::newRow("spaces between tags") << u"<ul> <li>a</li></ul>"_s << u"# "_s << 2 << 4;
        QTest::newRow("closed wrapper")
                << u"<div><ul><li>a</li></ul></div><p/>"_s << u"div"_s << 2 << 5;
        QTest::newRow("element in a pre") << u"<pre>a\n<b>b\nc</b>\nd</pre>"_s << u"b"_s << 3 << 4;
        QTest::newRow("pre") << u"<pre>a\n<b>b\nc</b>\nd</pre><p/>"_s << u"pre"_s << 2 << 5;
        QTest::newRow("in a closed frame")
                << u"<iframe><html><body><p>a</p></body></html></iframe>"_s << u"p"_s << 3 << 3;
        QTest::newRow("frame") << u"<iframe><html><body><p>a</p></body></html></iframe>"_s
                               << u"iframe"_s << 2 << 4;
        QTest::newRow("in a browser's shadow root")
                << u"<p/><input><shadow-root mode='user-agent'><u/></shadow-root></input>"_s
                << u"u"_s << 3 << 3;
        QTest::newRow("shadow host")
                << u"<x-a><shadow-root mode='open'><u/></shadow-root><b/></x-a>"_s << u"x-a"_s << 2
                << 7;
    }

    void ranges()
    {
        QFETCH(QString, html);
        QFETCH(QString, find);
        const Followed f(Followed::bodyOf(html));
        const int id = find.startsWith(u'#') ? f.page.findText(find.mid(1)) : f.id(find);
        QVERIFY(id != 0);
        QTEST(f.model.firstRow(id), "first");
        QTEST(f.model.lastRow(id), "last");
    }

    void missingChildrenArrive()
    {
        Followed f(Followed::bodyOf(u"<p>a</p>"_s));
        f.send(f.page.insert(f.id(u"body"_s), 1, u"<ul><li>b</li><li/></ul>"_s, false));
        QCOMPARE(f.needed, QList<int>({f.id(u"ul"_s)}));
        QCOMPARE(sourceText({f.model.rows().at(4)}), u"    [+ Show what is inside]\n"_s);
        // Asks again.
        f.model.toggleFold(f.model.rows().at(4).foldId);
        QCOMPARE(f.needed.size(), 2);
        f.answer();
        QVERIFY(f.isCurrent() && f.mirror.isCurrent());
    }

    void onlyANewPageResets()
    {
        Followed f(Followed::bodyOf(u"<p>a</p>"_s));
        QSignalSpy reset(&f.model, &SourceModel::modelReset);
        f.toggle(f.id(u"head"_s), FoldKind::Contents);
        f.tree.handleEvent(u"DOM.documentUpdated"_s, {});
        QCOMPARE(reset.count(), 1);
        QCOMPARE(f.model.rowCount(), 0);
        QVERIFY(f.model.state().open.isEmpty());
        f.tree.setDocument(f.page.document());
        QCOMPARE(reset.count(), 2);
        QCOMPARE(f.model.rowCount(), 4);
        QVERIFY(f.isCurrent() && f.mirror.isCurrent());
    }

    void replacedBody()
    {
        Followed f(Followed::bodyOf(u"<p>a</p>"_s));
        QSignalSpy reset(&f.model, &SourceModel::modelReset);
        f.send(f.page.remove(f.id(u"body"_s)));
        QCOMPARE(f.model.rowCount(), 1);
        f.send(f.page.insert(f.id(u"html"_s), 1, u"<body><p>new</p></body>"_s));
        QVERIFY(f.isCurrent() && f.mirror.isCurrent());
        f.send(f.page.remove(f.id(u"html"_s)));
        QCOMPARE(f.model.rowCount(), 0);
        QCOMPARE(reset.count(), 0);
    }

    // Sent by Chromium 156 while scripts changed a page, with the children and style attributes
    // it was asked for in between, and its description of the page at the end.
    void recordedPage()
    {
        QFile file(QFINDTESTDATA("pages/recorded.json"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QJsonObject recorded = QJsonDocument::fromJson(file.readAll()).object();
        DomTree tree;
        SourceModel model(&tree);
        const Mirror mirror(&model);
        tree.setDocument(recorded.value(u"document"_s).toObject());
        const auto play = [](DomTree &target, const QJsonValue &event) {
            const QString method = event[u"method"_s].toString();
            const QJsonObject params = event[u"params"_s].toObject();
            if (method == u"getAttributes"_s) {
                target.setAttributes(params.value(u"nodeId"_s).toInt(),
                                     params.value(u"result"_s).toObject());
            } else {
                target.handleEvent(method, params);
            }
        };
        const QJsonArray events = recorded.value(u"events"_s).toArray();
        QVERIFY(events.size() > 30);
        for (const QJsonValue &event : events) {
            play(tree, event);
            const QString method = event[u"method"_s].toString();
            QVERIFY2(model.rows() == SourceWriter(tree, model.state()).all(), qPrintable(method));
            QVERIFY2(mirror.isCurrent(), qPrintable(method));
        }

        DomTree final;
        final.setDocument(recorded.value(u"final"_s).toObject());
        for (const QJsonValue &event : recorded.value(u"finalEvents"_s).toArray())
            play(final, event);
        QCOMPARE(everythingIn(tree), everythingIn(final));
        QCOMPARE(sourceText(model.rows()),
                 u"[+ Show <head> page information]\n"
                 "<body [+1]>\n"
                 "  [+ Show comment]\n"
                 "  [+ Show <div> around this]\n"
                 "  <div>\n"
                 "    <main>\n"
                 "      <h1 style=\"color: red; font-size: 20px;\" [+1]>New &lt; title</h1>\n"
                 "      <p></p>\n"
                 "      <pre><code><span [+1]>if</span> <span>x</span>\n"
                 "        <span>y</span>\n"
                 "        end</code></pre>\n"
                 "      [+ Show <svg> picture code]\n"
                 "      <img src=\"data:,\" alt=\"none\">\n"
                 "      <input type=\"range\" value=\"3\">\n"
                 "      <textarea>a\n"
                 "       b</textarea>\n"
                 "      <iframe [+1]>\n"
                 "        [+ Show page inside <iframe>]\n"
                 "      </iframe>\n"
                 "      [+ Show <template> hidden pattern]\n"
                 "      [+ Show <script> program code]\n"
                 "      [+ Show comment]\n"
                 "      <ul [+1]>\n"
                 "        <li>e</li>\n"
                 "        <li>b</li>\n"
                 "        <li>\n"
                 "          c \n"
                 "          <em>d</em>\n"
                 "        </li>\n"
                 "      </ul>\n"
                 "      <x-card [+1]>\n"
                 "        <template shadowrootmode=\"open\">\n"
                 "          <section>\n"
                 "            <b>s</b>\n"
                 "            <slot></slot>\n"
                 "          </section>\n"
                 "        </template>\n"
                 "        light\n"
                 "      </x-card>\n"
                 "    </main>\n"
                 "    <footer></footer>\n"
                 "  </div>\n"
                 "  [+ Show 3 <div> around this]\n"
                 "  <p>\n"
                 "    deep \n"
                 "    <b>x</b>\n"
                 "  </p>\n"
                 "</body>\n"_s);
    }

    void largePage()
    {
        // Two nodes for each item: the element and its text.
        const int items = 10000;
        QString html;
        for (int i = 0; i < items; ++i)
            html += u"<p>%1</p>"_s.arg(i);
        Followed f(Followed::bodyOf(html));
        QVERIFY(f.tree.size() > 20000);
        QCOMPARE(f.model.rowCount(), items + 3);
        const int body = f.id(u"body"_s);
        const int middle = f.page.node(body)->children.at(items / 2)->id;
        QCOMPARE(f.model.firstRow(middle), items / 2 + 2);

        QSignalSpy inserted(&f.model, &SourceModel::rowsInserted);
        QSignalSpy changed(&f.model, &SourceModel::dataChanged);
        f.send(f.page.insert(body, items / 2, u"<h1>new</h1>"_s));
        QCOMPARE(announced(inserted), QStringList({u"5002-5002"_s}));
        f.send(f.page.setAttribute(body, u"class"_s, u"x"_s));
        QCOMPARE(changed.count(), 1);
        f.send(f.page.remove(middle));
        f.send(f.page.setText(f.page.findText(u"9999"_s), u"last"_s));
        QVERIFY(f.isCurrent() && f.mirror.isCurrent());
    }

    void randomChanges_data()
    {
        QTest::addColumn<uint>("seed");
        for (uint seed = 1; seed <= 20; ++seed)
            QTest::addRow("seed %u", seed) << seed;
    }

    // Any row of changes ends in the same rows as reading the page anew.
    void randomChanges()
    {
        QFETCH(uint, seed);
        QRandomGenerator random(seed);
        const auto pick = [&random](const auto &list) {
            return list.at(random.bounded(int(list.size())));
        };
        const QStringList snippets{
                u"text"_s,
                u" \n "_s,
                u"<p>one</p>"_s,
                u"<p>one<b>two</b>three</p>"_s,
                u"<div/>"_s,
                u"<div><div><span><i>x</i></span></div></div>"_s,
                u"<div>\n<section class='s'><div><p>y</p></div></section>\n</div>"_s,
                u"<!--c\nd-->"_s,
                u"<script src='s'>a\nb</script>"_s,
                u"<style>x</style>"_s,
                u"<svg><g><path d='M0'/></g></svg>"_s,
                u"<pre>a\n<b>b\n</b><i class='q'>c</i></pre>"_s,
                u"<pre><div><span>z</span></div><svg/>\n</pre>"_s,
                u"<template><div><p>t</p></div></template>"_s,
                u"<iframe src='f'><html><head/><body><div><p>in</p></div></body></html></iframe>"_s,
                u"<x-a><shadow-root mode='open'><div><slot/></div></shadow-root><p>l</p></x-a>"_s,
                u"<div><shadow-root mode='user-agent'><div/></shadow-root><p>u</p></div>"_s,
                u"<img src='i' id='i'/>"_s,
        };
        const QStringList attributes{u"class"_s, u"style"_s, u"href"_s, u"id"_s};
        Followed f(Followed::bodyOf(snippets.mid(2).join(QString())));

        for (int step = 0; step < 150; ++step) {
            const int id = pick(f.page.ids());
            const FakePage::Node *node = f.page.node(id);
            const bool isElement = node->type == 1;
            const bool holdsChildren = (isElement && !node->attached) || node->type == 11;
            const bool isText = node->type == 3 || node->type == 8;
            const bool isAttached = node->parent && node->parent->attached.get() == node;
            QString did;
            switch (random.bounded(8)) {
            case 0:
            case 1:
                if (holdsChildren) {
                    did = u"insert"_s;
                    f.send(f.page.insert(id, random.bounded(int(node->children.size()) + 1),
                                         pick(snippets), random.bounded(2) == 0));
                    // Sometimes other changes come before the answer.
                    if (random.bounded(3) > 0)
                        f.answer();
                }
                break;
            case 2:
                if (node->parent && !isAttached && node->type != 10
                    && (node->name != u"body"_s || random.bounded(10) == 0)
                    && node->name != u"html"_s) {
                    did = u"remove"_s;
                    f.send(f.page.remove(id));
                }
                break;
            case 3:
                if (isElement) {
                    did = u"attribute"_s;
                    f.send(random.bounded(3) == 0 ? f.page.removeAttribute(id, pick(attributes))
                                                  : f.page.setAttribute(id, pick(attributes),
                                                                        QString::number(step)));
                }
                break;
            case 4:
                if (isText) {
                    did = u"text"_s;
                    f.send(f.page.setText(id, pick(QStringList{u" "_s, u"a"_s, u"b\n c"_s})));
                }
                break;
            case 5:
                did = u"change"_s;
                f.model.setChanged(id, random.bounded(2) == 0);
                break;
            default: {
                did = u"fold"_s;
                QList<int> folds;
                for (const SourceRow &row : f.model.rows()) {
                    if (row.foldId != 0)
                        folds.append(row.foldId);
                }
                if (!folds.isEmpty())
                    f.model.toggleFold(pick(folds));
                break;
            }
            }

            const QString where = u"step %1: %2 %3"_s.arg(step).arg(did).arg(id);
            if (f.needed.isEmpty())
                QVERIFY2(f.isCurrent(), qPrintable(where));
            QVERIFY2(f.model.rows() == SourceWriter(f.tree, f.model.state()).all(),
                     qPrintable(where));
            QVERIFY2(f.mirror.isCurrent(), qPrintable(where));
            if (step % 10 == 0)
                checkRows(f, where);
        }
        f.answer();
        QVERIFY(f.isCurrent());
    }

    // What the page should have after typing, and what the source shows meanwhile.
    void typing()
    {
        Followed f(Followed::bodyOf(u"<p>\n  1 &lt; 2\n  or 3\n</p>"_s));
        const int text = f.page.findText(u"or 3"_s);
        QSignalSpy edited(&f.model, &SourceModel::edited);
        QSignalSpy ended(&f.model, &SourceModel::editEnded);
        QCOMPARE(f.model.startEdit(text, {}, 3), u"1 < 2 or 3"_s);
        QVERIFY(f.model.isEditing());
        // As it is, without escapes.
        QVERIFY(f.text().contains(u"<p> 1 < 2 or 3 </p>"));
        f.model.edit(u"1 < 2 or 4"_s);
        QCOMPARE(edited.size(), 1);
        QCOMPARE(edited.first().first().value<SourcePlace>(), (SourcePlace{text, {}}));
        QCOMPARE(edited.first().last(), u"\n  1 < 2\n  or 4\n"_s);
        // Until the page has it, and also when it has something else.
        f.send(f.page.setText(text, u"mine"_s));
        QVERIFY(f.text().contains(u"<p> 1 < 2 or 4 </p>"));
        f.model.endEdit();
        QCOMPARE(ended.size(), 1);
        QVERIFY(!f.model.isEditing());
        QVERIFY(f.text().contains(u"1 < 2 or 4"));
        f.send(f.page.setText(text, u"\n  1 < 2\n  or 4\n"_s));
        f.model.forgetDraft();
        QVERIFY(f.text().contains(u"<p> 1 &lt; 2 or 4 </p>"));
        QVERIFY(f.isCurrent());
        // Nothing is typed any more.
        f.model.edit(u"x"_s);
        QCOMPARE(edited.size(), 1);
    }

    void typingAnAttribute()
    {
        const QString file = "data:,"_L1 + QString(200, u'x');
        Followed f(Followed::bodyOf(u"<img alt='' src='%1' title='t'/>"_s.arg(file)));
        const int image = f.id(u"img"_s);
        QSignalSpy edited(&f.model, &SourceModel::edited);
        // All of it, also what is cut off otherwise.
        QCOMPARE(f.model.startEdit(image, u"src"_s, 0), file);
        QVERIFY(f.text().contains(file));
        QCOMPARE(f.model.startEdit(image, u"alt"_s, 0), QString());
        f.model.edit(u"\"A\""_s);
        QVERIFY(f.text().contains(u"alt=\"\"A\"\""));
        f.model.cancelEdit();
        QCOMPARE(edited.last().last(), QString());
        // Only what can be seen can be edited.
        QCOMPARE(f.model.startEdit(image, u"title"_s, 0), QVariant());
        QCOMPARE(f.model.startEdit(image, u"none"_s, 0), QVariant());
        QVERIFY(!f.model.isEditing());
    }

    void addressThatMakesNoSense()
    {
        Followed f(Followed::bodyOf(u"<a href='/x'>Read</a><img src='/y'/>"_s));
        const SourcePlace place{f.id(u"a"_s), u"href"_s};
        const auto remark = [&](int nodeId) {
            return f.model.index(f.model.firstRow(nodeId)).data(SourceModel::RemarkRole).toString();
        };
        QCOMPARE(f.model.startEdit(place.node, place.attribute, 0), u"/x"_s);
        f.model.edit(u"https://"_s);
        QSignalSpy changed(&f.model, &SourceModel::dataChanged);
        f.model.setRemark(place, SourceRemark{place, SourceRemark::NoSite, u"https://"_s});
        QVERIFY(changed.last().last().value<QList<int>>().contains(SourceModel::RemarkRole));
        QCOMPARE(remark(place.node), u"Add a site after https://. Your old link still works."_s);
        // What was typed stays there, though the page doesn't have it.
        f.model.endEdit();
        f.model.forgetDraft();
        QVERIFY(f.text().contains(u"<a href=\"https://\">"));
        QVERIFY(f.isCurrent());
        QCOMPARE(f.model.startEdit(place.node, place.attribute, 0), u"https://"_s);
        f.model.endEdit();

        const SourcePlace picture{f.id(u"img"_s), u"src"_s};
        f.model.setRemark(picture, SourceRemark{picture, SourceRemark::NoAddress, u"http://["_s});
        QCOMPARE(remark(picture.node), u"This address doesn't work. Your old picture stays."_s);
        f.model.setRemark(place, std::nullopt);
        f.model.forgetDraft();
        QCOMPARE(remark(place.node), QString());
        QVERIFY(f.text().contains(u"<a href=\"/x\">"));

        f.send(f.page.remove(picture.node));
        QVERIFY(f.isCurrent());
        f.tree.setDocument(f.page.document());
        QVERIFY(f.isCurrent());
    }

    // The page put something else where somebody had typed.
    void replacedByThePage_data()
    {
        QTest::addColumn<QString>("html");
        QTest::addColumn<QString>("name");
        QTest::addColumn<QString>("attribute");
        QTest::newRow("text in its tags") << u"<p>Page</p>"_s << u"p"_s << QString();
        QTest::newRow("text in a line") << u"<p>Page<b>x</b></p>"_s << u"p"_s << QString();
        QTest::newRow("lines") << u"<pre>Page\nb\nc</pre>"_s << u"pre"_s << QString();
        QTest::newRow("attribute") << u"<a href='Page'>x</a>"_s << u"a"_s << u"href"_s;
        QTest::newRow("empty") << u"<p>Page</p>"_s << u"p"_s << u"empty"_s;
    }
    void replacedByThePage()
    {
        QFETCH(QString, html);
        QFETCH(QString, name);
        QFETCH(QString, attribute);
        const bool isEmpty = attribute == u"empty";
        Followed f(Followed::bodyOf(html));
        const SourcePlace place = attribute.isEmpty() || isEmpty
                ? SourcePlace{f.page.findText(u"Page"_s), {}}
                : SourcePlace{f.id(name), attribute};
        const auto notes = [&] {
            QList<int> rows;
            for (int row = 0; row < f.model.rowCount(); ++row) {
                const QModelIndex index = f.model.index(row);
                if (index.data(SourceModel::ReplacedRole).toBool())
                    rows.append(row);
                if (index.data(SourceModel::ReplacedRole).toBool()
                    != !index.data(SourceModel::RemarkRole).toString().isEmpty())
                    return QList{-1};
            }
            return rows;
        };
        QSignalSpy wanted(&f.model, &SourceModel::putBackWanted);
        QVERIFY(f.model.startEdit(place.node, place.attribute, 0).isValid());
        f.model.edit(u"mine"_s);
        if (isEmpty)
            f.send(f.page.setText(place.node, {}));
        f.model.setRemark(place, SourceRemark{place, SourceRemark::Replaced, u"mine"_s});
        // Not while somebody types there.
        QCOMPARE(notes(), QList<int>());
        QVERIFY(f.text().contains(u"mine"));
        f.model.endEdit();
        f.model.forgetDraft();
        QVERIFY(!f.text().contains(u"mine"));
        QCOMPARE(notes().size(), 1);
        QVERIFY(notes().first() >= 0);
        QVERIFY(f.isCurrent());
        f.model.putBack(0);
        QCOMPARE(wanted.size(), 0);
        f.model.putBack(notes().first());
        QCOMPARE(wanted.first().first().value<SourcePlace>(), place);
        f.model.setRemark(place, std::nullopt);
        QCOMPARE(notes(), QList<int>());
        QVERIFY(f.isCurrent());
    }

    void typingInALineOfPre()
    {
        Followed f(Followed::bodyOf(u"<pre>one\n  two\nthree</pre>"_s));
        const int text = f.page.findText(u"one"_s);
        QSignalSpy edited(&f.model, &SourceModel::edited);
        QCOMPARE(f.model.startEdit(text, {}, 4), u"  two"_s);
        f.model.edit(u" 2"_s);
        QCOMPARE(edited.last().last(), u"one\n 2\nthree"_s);
        QVERIFY(f.mirror.isCurrent());
    }

    // A place to write stays where a text was deleted, but not where the page has an empty one.
    void emptiedText()
    {
        Followed f(Followed::bodyOf(u"<p>See <b>this</b></p>"_s));
        const int text = f.page.findText(u"See"_s);
        const int rows = f.model.rowCount();
        QCOMPARE(f.model.startEdit(text, {}, 0), u"See"_s);
        f.model.edit({});
        QCOMPARE(f.model.rowCount(), rows);
        f.model.endEdit();
        f.model.setChanged(f.id(u"p"_s), true);
        f.send(f.page.setText(text, {}));
        f.model.forgetDraft();
        QCOMPARE(f.model.rowCount(), rows);
        QCOMPARE(f.model.startEdit(text, {}, 0), QString());
        QVERIFY(f.model.isEditing());

        Followed other(Followed::bodyOf(u"<p>See <b>this</b></p>"_s));
        other.send(other.page.setText(other.page.findText(u"See"_s), {}));
        QCOMPARE(other.model.rowCount(), rows - 1);
    }

    void typedIntoIsGone()
    {
        Followed f(Followed::bodyOf(u"<h1>One</h1><p>Two</p>"_s));
        QVERIFY(f.model.startEdit(f.page.findText(u"One"_s), {}, 0).isValid());
        QSignalSpy editing(&f.model, &SourceModel::editingChanged);
        f.send(f.page.remove(f.id(u"h1"_s)));
        QVERIFY(!f.model.isEditing());
        QCOMPARE(editing.size(), 1);
        QVERIFY(f.isCurrent());

        QVERIFY(f.model.startEdit(f.page.findText(u"Two"_s), {}, 0).isValid());
        f.tree.setDocument(f.page.document());
        QVERIFY(!f.model.isEditing());
        QVERIFY(f.isCurrent());
    }

private:
    // The source with every fold open. Node ids differ between two readings of a page, this
    // doesn't.
    static QString everythingIn(const DomTree &tree)
    {
        SourceState state;
        for (int id = 1; id < 10000; ++id) {
            for (const FoldKind kind :
                 {FoldKind::Contents, FoldKind::Attributes, FoldKind::Wrapper}) {
                state.open.insert(foldIdOf(id, kind));
            }
        }
        return sourceText(SourceWriter(tree, state).all());
    }

    static void checkRows(const Followed &f, const QString &where)
    {
        QSet<std::pair<int, std::pair<int, int>>> seen;
        for (const SourceRow &row : f.model.rows())
            seen.insert({row.node, {row.part, row.line}});
        QVERIFY2(seen.size() == f.model.rowCount(), qPrintable(where));

        for (const int id : f.page.ids()) {
            if (!f.tree.node(id))
                continue;
            const QString node = where + u", node %1"_s.arg(id);
            const int first = f.model.firstRow(id);
            const int last = f.model.lastRow(id);
            if (first < 0) {
                QVERIFY2(last < 0, qPrintable(node));
                continue;
            }
            QVERIFY2(first <= last && last < f.model.rowCount(), qPrintable(node));
            // An element's rows are among those of the element around it.
            const int parent = f.tree.parentOf(id);
            if (parent != 0) {
                QVERIFY2(f.model.firstRow(parent) <= first, qPrintable(node));
                QVERIFY2(f.model.lastRow(parent) >= last, qPrintable(node));
            }
            // Every row of a node is in its range.
            for (int row = 0; row < f.model.rowCount(); ++row) {
                if (f.model.rows().at(row).node == id)
                    QVERIFY2(row >= first && row <= last, qPrintable(node));
            }
        }
    }
};

QTEST_GUILESS_MAIN(TestSourceModel)
#include "tst_sourcemodel.moc"
