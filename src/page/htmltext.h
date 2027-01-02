// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "domtree.h"

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace wakaba {

// The text of an HTML page, read once more to know where in it everything is. With that, an edit
// of the page changes the same place in the text, and nothing else in it.
//
// Only what is in the text as it is in the page has a place. What the browser adds or repairs,
// and what a script made, has none.
class HtmlText
{
public:
    // Bytes of the text. Empty when there is no such place.
    struct Range
    {
        qsizetype from = 0;
        qsizetype to = 0;

        qsizetype size() const { return to - from; }
        bool isEmpty() const { return from == to; }
    };
    struct Attribute
    {
        QString name;
        QString value;
        // From its name to the end of its value.
        Range place = {};
        // Its value, with the quotes around it. Empty for one without a value.
        Range written = {};
    };
    struct Node
    {
        DomNode::Type type = DomNode::Document;
        int parent = -1;
        // Of an element as in DomNode. Of the document, what <!doctype> names.
        QString name = {};
        QString value = {};
        QList<Attribute> attributes = {};
        // Of a <template>, what it holds.
        QList<int> children = {};
        // The start tag of an element, or a text.
        Range place = {};
        // Of an element that is no HTML, like those of a drawing.
        enum { Html, Svg, MathMl } space = Html;
    };
    // A node of the page and the same one in the text.
    struct Pair
    {
        int node = 0;
        // What the page has there isn't what the text says, so these can't be changed.
        QStringList otherAttributes = {};
    };
    struct Edit
    {
        // One of nodes().
        int node = 0;
        // Empty for the text of the node.
        QString attribute = {};
        // Nothing when the attribute is gone.
        std::optional<QString> value = {};
    };

    // Takes UTF-8.
    explicit HtmlText(const QByteArray &text);

    // False for a text that isn't UTF-8.
    bool isReadable() const { return !m_nodes.isEmpty(); }
    QByteArray text() const { return m_text; }
    // The first one is the document.
    const QList<Node> &nodes() const { return m_nodes; }

    // Which node of a page is which of these, by the page's node ids. For the page as it was
    // loaded from this text, before anybody changed it.
    QHash<int, Pair> pairedWith(const DomTree &page) const;
    // Whether the text or this attribute of a node can be changed. Also for an attribute that it
    // doesn't have yet.
    bool canChange(int node, const QString &attribute = {}) const;

    // The text with these edits. Nothing when one of them has no place, or when the result would
    // be another page than this one with just these edits.
    std::optional<QByteArray> withEdits(const QList<Edit> &edits) const;

private:
    struct Change
    {
        Range place;
        QByteArray text;
        bool isNewAttribute = false;
    };

    std::optional<Change> changeFor(const Edit &edit) const;
    std::optional<Change> changeOfAttribute(const Node &node, const Edit &edit) const;
    bool isThisWith(const HtmlText &result, const QList<Edit> &edits) const;

    QByteArray m_text;
    QList<Node> m_nodes;
};

} // namespace wakaba
