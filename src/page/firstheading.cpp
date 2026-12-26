// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "firstheading.h"

#include "domtree.h"

#include <QList>

#include <algorithm>

namespace wakaba {

using namespace Qt::StringLiterals;

namespace {

bool isHeading(const DomNode &node)
{
    return node.type == DomNode::Element && !node.svg && node.name.size() == 2
            && node.name.at(0) == u'h' && node.name.at(1) >= u'1' && node.name.at(1) <= u'6';
}

// Nodes come in the order they are written, until visit() returns false.
template <typename Visit>
void walk(const DomTree &tree, int from, Visit visit)
{
    QList<int> waiting{from};
    while (!waiting.isEmpty()) {
        const DomNode *node = tree.node(waiting.takeLast());
        if (!node)
            continue;
        if (!visit(*node))
            return;
        std::copy(node->children.crbegin(), node->children.crend(), std::back_inserter(waiting));
    }
}

QString textIn(const DomTree &tree, int element)
{
    QString text;
    walk(tree, element, [&](const DomNode &node) {
        if (node.type == DomNode::Text)
            text += node.value;
        return true;
    });
    return text.simplified();
}

} // namespace

QString firstHeading(const DomTree &tree)
{
    QString heading;
    walk(tree, tree.document(), [&](const DomNode &node) {
        if (isHeading(node)) {
            if (const QString text = textIn(tree, node.id); !text.isEmpty())
                heading = u"<%1>%2</%1>"_s.arg(node.name, text);
        }
        return heading.isEmpty();
    });
    return heading;
}

} // namespace wakaba
