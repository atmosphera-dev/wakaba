// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>

namespace wakaba {

struct DomAttribute
{
    QString name;
    QString value;

    bool operator==(const DomAttribute &) const = default;
};

struct DomNode
{
    // The values are those of the DOM standard, as DevTools sends them.
    enum Type {
        Element = 1,
        Text = 3,
        CData = 4,
        ProcessingInstruction = 7,
        Comment = 8,
        Document = 9,
        Doctype = 10,
        Fragment = 11,
    };

    // How a node hangs on its parent.
    enum Link {
        Child,
        // What a <template> holds.
        TemplateContent,
        // The page inside an iframe.
        FrameDocument,
        ShadowRoot,
        // The browser's own parts of an element, such as the inside of a slider.
        BrowserShadowRoot,
        // ::before and the like.
        PseudoElement,
    };

    int id = 0;
    // Another id, which stays the same when all others are given anew. 0 when nobody said it.
    int backendId = 0;
    // 0 for the document.
    int parent = 0;
    int type = 0;
    Link link = Child;
    // Lower case for HTML elements, as written for others.
    QString name;
    QString value;
    // "open" or "closed" for a shadow root of the page.
    QString shadowMode;
    bool svg = false;
    // False when the browser said there are children but has not sent them.
    bool childrenKnown = true;
    QList<DomAttribute> attributes;
    QList<int> children;
    // Everything below this node that is not a child, in the order of Link.
    QList<int> attached;

    bool operator==(const DomNode &) const = default;
};

// The page's tree as DevTools describes it, kept current from DevTools events.
//
// Events about nodes that are not in the tree change nothing.
class DomTree : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    // Takes the result of DOM.getDocument.
    void setDocument(const QJsonObject &result);
    // Takes a DevTools event. Returns false when the event is not about the tree.
    bool handleEvent(const QString &method, const QJsonObject &params);
    // Takes the result of DOM.getAttributes, the answer to inlineStylesInvalidated.
    void setAttributes(int nodeId, const QJsonObject &result);
    // Asks again for children that have not arrived.
    void requestChildren(int nodeId);

    // 0 when there is no document.
    int document() const { return m_document; }
    int size() const { return int(m_nodes.size()); }
    // nullptr when there is no such node. Valid until the next change.
    const DomNode *node(int nodeId) const;
    // The parent's id, or 0.
    int parentOf(int nodeId) const;
    // The present id of the node with this backend id, or 0.
    int nodeOf(int backendId) const { return m_backendIds.value(backendId); }

    bool operator==(const DomTree &other) const;

signals:
    // Everything was replaced.
    void documentReset();
    // A child or an attached node was added or removed, or its text changed.
    void childChanged(int parentId, int childId);
    // All children of the node were replaced.
    void childrenReplaced(int nodeId);
    void attributesChanged(int nodeId);
    // These nodes are gone from the tree.
    void nodesRemoved(const QList<int> &nodeIds);

    // Requests to whoever talks to the browser.

    // The page was replaced: call DOM.getDocument.
    void documentNeeded();
    // Call DOM.requestChildNodes with depth -1 and pierce.
    void childrenNeeded(int nodeId);
    // The style attributes in the tree are out of date: call DOM.getAttributes for each.
    void inlineStylesInvalidated(const QList<int> &nodeIds);

private:
    void clear();
    int add(const QJsonObject &json, int parent, DomNode::Link link, QList<int> *incomplete);
    QList<int> remove(int nodeId);
    bool isInside(int nodeId, int ancestor) const;
    bool insert(const QJsonObject &json, int parent, DomNode::Link link, int previous);
    bool detach(int parent, int nodeId);
    void setChildren(int nodeId, const QJsonArray &children);
    void setChildCount(int nodeId, int count);
    void setAttribute(int nodeId, const QString &name, const QString &value);
    void removeAttribute(int nodeId, const QString &name);
    void setText(int nodeId, const QString &text);
    void invalidateStyles(const QJsonArray &nodeIds);

    QHash<int, DomNode> m_nodes;
    // The nodes by their backend ids.
    QHash<int, int> m_backendIds;
    int m_document = 0;
};

} // namespace wakaba
