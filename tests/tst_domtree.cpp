// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "domtree.h"
#include "fakepage.h"

#include <QSignalSpy>
#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;

class TestDomTree : public QObject
{
    Q_OBJECT

private:
    const QString m_html = u"<!DOCTYPE html><html><head><title>T</title></head><body>"
                           "<h1 class='big' style='color: red'>Hi</h1><p>One<b>two</b></p>"
                           "<ul><li>a</li><li>b</li></ul></body></html>"_s;

    static bool send(DomTree &tree, const FakePage::Event &event)
    {
        return tree.handleEvent(event.method, event.params);
    }
    // Whether the tree is what the page would be described as now.
    static bool isCurrent(const DomTree &tree, const FakePage &page)
    {
        DomTree fresh;
        fresh.setDocument(page.document());
        return tree == fresh;
    }

private slots:
    void readsADocument()
    {
        const FakePage page(m_html);
        DomTree tree;
        QCOMPARE(tree.document(), 0);
        QSignalSpy reset(&tree, &DomTree::documentReset);
        tree.setDocument(page.document());
        QCOMPARE(reset.count(), 1);
        QCOMPARE(tree.size(), page.ids().size());

        const DomNode *h1 = tree.node(page.find(u"h1"_s));
        QVERIFY(h1);
        QCOMPARE(h1->name, u"h1"_s);
        QCOMPARE(h1->type, int(DomNode::Element));
        QCOMPARE(h1->parent, page.find(u"body"_s));
        const QList<DomAttribute> attributes{{u"class"_s, u"big"_s}, {u"style"_s, u"color: red"_s}};
        QCOMPARE(h1->attributes, attributes);
        QCOMPARE(h1->children.size(), 1);
        QCOMPARE(tree.node(h1->children.first())->value, u"Hi"_s);
        QCOMPARE(tree.parentOf(tree.document()), 0);
    }

    void keepsAttachedNodesApartFromChildren()
    {
        const FakePage page(u"<!DOCTYPE html><html><body><iframe><p>in</p></iframe>"
                            "<template><i>t</i></template>"
                            "<div><shadow-root mode='open'><b>s</b></shadow-root>light</div>"
                            "<input><shadow-root mode='user-agent'><u>x</u></shadow-root></input>"
                            "</body></html>"_s);
        DomTree tree;
        tree.setDocument(page.document());
        const auto linkIn = [&](const QString &name) {
            const DomNode *node = tree.node(page.find(name));
            return node->attached.size() == 1 ? tree.node(node->attached.first())->link
                                              : DomNode::Child;
        };
        QCOMPARE(linkIn(u"iframe"_s), DomNode::FrameDocument);
        QCOMPARE(linkIn(u"template"_s), DomNode::TemplateContent);
        QCOMPARE(linkIn(u"div"_s), DomNode::ShadowRoot);
        QCOMPARE(linkIn(u"input"_s), DomNode::BrowserShadowRoot);
        QCOMPARE(tree.node(page.find(u"div"_s))->children.size(), 1);
        QCOMPARE(tree.node(tree.parentOf(page.find(u"b"_s)))->shadowMode, u"open"_s);
    }

    void insertsAndRemoves()
    {
        FakePage page(m_html);
        DomTree tree;
        tree.setDocument(page.document());
        QSignalSpy changed(&tree, &DomTree::childChanged);
        QSignalSpy removed(&tree, &DomTree::nodesRemoved);
        const int list = page.find(u"ul"_s);

        for (const int place : {0, 2, 4}) {
            for (const FakePage::Event &event : page.insert(list, place, u"<li>n<i>x</i></li>"_s))
                QVERIFY(send(tree, event));
            QVERIFY(isCurrent(tree, page));
        }
        QCOMPARE(changed.count(), 3);
        QCOMPARE(changed.first().first().toInt(), list);
        QCOMPARE(removed.count(), 0);

        const int size = tree.size();
        QVERIFY(send(tree, page.remove(list)));
        QVERIFY(isCurrent(tree, page));
        QCOMPARE(removed.count(), 1);
        QCOMPARE(removed.first().first().value<QList<int>>().size(), size - tree.size());
        QVERIFY(!tree.node(list));
    }

    void changesAttributes()
    {
        FakePage page(m_html);
        DomTree tree;
        tree.setDocument(page.document());
        QSignalSpy changed(&tree, &DomTree::attributesChanged);
        const int h1 = page.find(u"h1"_s);

        const FakePage::Event modify = page.setAttribute(h1, u"style"_s, u"color: blue"_s);
        // The second time nothing is new.
        QVERIFY(send(tree, modify) && send(tree, modify));
        QCOMPARE(changed.count(), 1);
        QVERIFY(send(tree, page.setAttribute(h1, u"id"_s, u"top"_s)));
        QVERIFY(isCurrent(tree, page));
        const FakePage::Event removal = page.removeAttribute(h1, u"class"_s);
        QVERIFY(send(tree, removal) && send(tree, removal));
        QVERIFY(isCurrent(tree, page));
        QCOMPARE(changed.count(), 3);
    }

    void changesText()
    {
        FakePage page(m_html);
        DomTree tree;
        tree.setDocument(page.document());
        QSignalSpy changed(&tree, &DomTree::childChanged);
        const int text = page.findText(u"Hi"_s);
        const FakePage::Event event = page.setText(text, u"Bye"_s);
        QVERIFY(send(tree, event) && send(tree, event));
        QVERIFY(isCurrent(tree, page));
        QCOMPARE(changed.count(), 1);
        QCOMPARE(changed.first(), QList<QVariant>({page.find(u"h1"_s), text}));
    }

    void asksForMissingChildren()
    {
        FakePage page(m_html);
        DomTree tree;
        tree.setDocument(page.document());
        QSignalSpy needed(&tree, &DomTree::childrenNeeded);
        const int body = page.find(u"body"_s);
        for (const FakePage::Event &event :
             page.insert(body, 0, u"<nav><a>1</a><a>2</a></nav>"_s, false)) {
            send(tree, event);
        }
        const int nav = page.find(u"nav"_s);
        QCOMPARE(needed.count(), 1);
        QCOMPARE(needed.first().first().toInt(), nav);
        QVERIFY(!tree.node(nav)->childrenKnown);

        tree.requestChildren(nav);
        QCOMPARE(needed.count(), 2);
        send(tree, page.children(nav));
        QVERIFY(isCurrent(tree, page));
        tree.requestChildren(nav);
        QCOMPARE(needed.count(), 2);
    }

    void aSingleTextIsNotMissing()
    {
        FakePage page(m_html);
        DomTree tree;
        tree.setDocument(page.document());
        QSignalSpy needed(&tree, &DomTree::childrenNeeded);
        for (const FakePage::Event &event :
             page.insert(page.find(u"body"_s), 0, u"<h2>Text</h2>"_s, false)) {
            send(tree, event);
        }
        QCOMPARE(needed.count(), 0);
        QVERIFY(isCurrent(tree, page));
    }

    void countUpdates()
    {
        FakePage page(m_html);
        DomTree tree;
        tree.setDocument(page.document());
        QSignalSpy needed(&tree, &DomTree::childrenNeeded);
        QSignalSpy replaced(&tree, &DomTree::childrenReplaced);
        const int list = page.find(u"ul"_s);
        const auto count = [&](int children) {
            tree.handleEvent(u"DOM.childNodeCountUpdated"_s,
                             {{u"nodeId"_s, list}, {u"childNodeCount"_s, children}});
        };

        count(2);
        QCOMPARE(replaced.count(), 0);
        count(5);
        QCOMPARE(needed.count(), 1);
        QVERIFY(!tree.node(list)->childrenKnown);
        QVERIFY(tree.node(list)->children.isEmpty());
        count(0);
        QVERIFY(tree.node(list)->childrenKnown);
        QCOMPARE(replaced.count(), 2);
        send(tree, page.children(list));
        QVERIFY(isCurrent(tree, page));
    }

    void repeatedChildrenAreNotGone()
    {
        const FakePage page(m_html);
        DomTree tree;
        tree.setDocument(page.document());
        QSignalSpy removed(&tree, &DomTree::nodesRemoved);
        send(tree, page.children(page.find(u"body"_s)));
        QCOMPARE(removed.count(), 0);
        QVERIFY(isCurrent(tree, page));
    }

    void shadowRootsAndPseudoElements()
    {
        const FakePage page(m_html);
        DomTree tree;
        tree.setDocument(page.document());
        const int host = page.find(u"p"_s);
        const QJsonObject pseudo{{u"nodeId"_s, 900}, {u"nodeType"_s, 1}, {u"nodeName"_s, u"::b"_s}};
        const QJsonObject root{{u"nodeId"_s, 901},
                               {u"nodeType"_s, 11},
                               {u"nodeName"_s, u"#document-fragment"_s},
                               {u"shadowRootType"_s, u"closed"_s}};
        QVERIFY(tree.handleEvent(u"DOM.pseudoElementAdded"_s,
                                 {{u"parentId"_s, host}, {u"pseudoElement"_s, pseudo}}));
        QVERIFY(tree.handleEvent(u"DOM.shadowRootPushed"_s,
                                 {{u"hostId"_s, host}, {u"root"_s, root}}));
        QCOMPARE(tree.node(host)->attached, QList<int>({901, 900}));
        QCOMPARE(tree.node(900)->link, DomNode::PseudoElement);
        QCOMPARE(tree.node(901)->shadowMode, u"closed"_s);

        tree.handleEvent(u"DOM.shadowRootPopped"_s, {{u"hostId"_s, host}, {u"rootId"_s, 901}});
        tree.handleEvent(u"DOM.pseudoElementRemoved"_s,
                         {{u"parentId"_s, host}, {u"pseudoElementId"_s, 900}});
        QVERIFY(isCurrent(tree, page));
    }

    void reportsInlineStyles()
    {
        FakePage page(m_html);
        DomTree tree;
        tree.setDocument(page.document());
        QSignalSpy invalidated(&tree, &DomTree::inlineStylesInvalidated);
        const int h1 = page.find(u"h1"_s);
        QVERIFY(tree.handleEvent(u"DOM.inlineStyleInvalidated"_s,
                                 {{u"nodeIds"_s, QJsonArray{h1, 9999}}}));
        QCOMPARE(invalidated.count(), 1);
        QCOMPARE(invalidated.first().first().value<QList<int>>(), QList<int>({h1}));
        QVERIFY(tree.handleEvent(u"DOM.inlineStyleInvalidated"_s,
                                 {{u"nodeIds"_s, QJsonArray{9999}}}));
        QCOMPARE(invalidated.count(), 1);

        QSignalSpy changed(&tree, &DomTree::attributesChanged);
        page.setAttribute(h1, u"style"_s, u"font-size: 76px;"_s);
        const QJsonObject answer{
                {u"attributes"_s,
                 QJsonArray{u"class"_s, u"big"_s, u"style"_s, u"font-size: 76px;"_s}}};
        tree.setAttributes(h1, answer);
        tree.setAttributes(h1, answer);
        tree.setAttributes(9999, answer);
        // A failed request has no attributes. That doesn't mean there are none.
        tree.setAttributes(h1, {});
        QCOMPARE(changed.count(), 1);
        QVERIFY(isCurrent(tree, page));
    }

    void documentUpdated()
    {
        const FakePage page(m_html);
        DomTree tree;
        tree.setDocument(page.document());
        QSignalSpy reset(&tree, &DomTree::documentReset);
        QSignalSpy needed(&tree, &DomTree::documentNeeded);
        QVERIFY(tree.handleEvent(u"DOM.documentUpdated"_s, {}));
        QCOMPARE(reset.count(), 1);
        QCOMPARE(needed.count(), 1);
        QCOMPARE(tree.size(), 0);
        QCOMPARE(tree.document(), 0);
    }

    void ignoresUnknownNodes()
    {
        const FakePage page(m_html);
        DomTree tree;
        tree.setDocument(page.document());
        const int body = page.find(u"body"_s);
        const int h1 = page.find(u"h1"_s);
        const QJsonObject node{{u"nodeId"_s, 500}, {u"nodeType"_s, 1}, {u"localName"_s, u"i"_s}};
        const QJsonObject loop{{u"nodeId"_s, body}, {u"nodeType"_s, 1}, {u"localName"_s, u"i"_s}};
        const QList<FakePage::Event> events{
                {u"DOM.childNodeInserted"_s, {{u"parentNodeId"_s, 999}, {u"node"_s, node}}},
                {u"DOM.childNodeInserted"_s,
                 {{u"parentNodeId"_s, body}, {u"previousNodeId"_s, 999}, {u"node"_s, node}}},
                {u"DOM.childNodeInserted"_s, {{u"parentNodeId"_s, body}}},
                // A node can't be inside itself.
                {u"DOM.childNodeInserted"_s, {{u"parentNodeId"_s, h1}, {u"node"_s, loop}}},
                {u"DOM.childNodeRemoved"_s, {{u"parentNodeId"_s, body}, {u"nodeId"_s, 999}}},
                {u"DOM.childNodeRemoved"_s, {{u"parentNodeId"_s, h1}, {u"nodeId"_s, body}}},
                {u"DOM.childNodeRemoved"_s,
                 {{u"parentNodeId"_s, 0}, {u"nodeId"_s, tree.document()}}},
                {u"DOM.childNodeCountUpdated"_s, {{u"nodeId"_s, 999}, {u"childNodeCount"_s, 3}}},
                {u"DOM.setChildNodes"_s, {{u"parentId"_s, 0}, {u"nodes"_s, QJsonArray{node}}}},
                {u"DOM.attributeModified"_s,
                 {{u"nodeId"_s, 999}, {u"name"_s, u"a"_s}, {u"value"_s, u"b"_s}}},
                {u"DOM.attributeRemoved"_s, {{u"nodeId"_s, 999}, {u"name"_s, u"a"_s}}},
                {u"DOM.characterDataModified"_s,
                 {{u"nodeId"_s, 999}, {u"characterData"_s, u"x"_s}}},
                {u"DOM.inlineStyleInvalidated"_s, {}},
                {u"DOM.shadowRootPopped"_s, {{u"hostId"_s, h1}, {u"rootId"_s, 999}}},
        };
        for (const FakePage::Event &event : events) {
            QVERIFY2(send(tree, event), qPrintable(event.method));
            QVERIFY2(isCurrent(tree, page), qPrintable(event.method));
        }
        QVERIFY(!tree.handleEvent(u"CSS.styleSheetAdded"_s, {}));
        QVERIFY(!tree.handleEvent(u"DOM.somethingNew"_s, {}));
    }
};

QTEST_GUILESS_MAIN(TestDomTree)
#include "tst_domtree.moc"
