// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "domtree.h"

#include <algorithm>
#include <utility>

namespace wakaba {

using namespace Qt::StringLiterals;

namespace {

QList<DomAttribute> attributesFrom(const QJsonArray &flat)
{
    QList<DomAttribute> attributes;
    attributes.reserve(flat.size() / 2);
    for (qsizetype i = 0; i + 1 < flat.size(); i += 2)
        attributes.append({flat.at(i).toString(), flat.at(i + 1).toString()});
    return attributes;
}

DomNode::Link shadowLink(const QJsonObject &json)
{
    return json.value("shadowRootType"_L1) == "user-agent"_L1 ? DomNode::BrowserShadowRoot
                                                              : DomNode::ShadowRoot;
}

// A node without anything below it.
DomNode nodeFrom(const QJsonObject &json, int parent, DomNode::Link link)
{
    DomNode node;
    node.id = json.value("nodeId"_L1).toInt();
    node.backendId = json.value("backendNodeId"_L1).toInt();
    node.parent = parent;
    node.type = json.value("nodeType"_L1).toInt();
    node.link = link;
    node.name = json.value("localName"_L1).toString();
    if (node.name.isEmpty())
        node.name = json.value("nodeName"_L1).toString();
    node.value = json.value("nodeValue"_L1).toString();
    if (link == DomNode::ShadowRoot)
        node.shadowMode = json.value("shadowRootType"_L1).toString();
    node.svg = json.value("isSVG"_L1).toBool();
    node.childrenKnown =
            json.contains("children"_L1) || json.value("childNodeCount"_L1).toInt() == 0;
    node.attributes = attributesFrom(json.value("attributes"_L1).toArray());
    return node;
}

struct Part
{
    QJsonObject json;
    DomNode::Link link;
};

// What is directly below a node, attached nodes first.
QList<Part> partsOf(const QJsonObject &json)
{
    QList<Part> parts;
    if (const QJsonValue content = json.value("templateContent"_L1); content.isObject())
        parts.append({content.toObject(), DomNode::TemplateContent});
    if (const QJsonValue document = json.value("contentDocument"_L1); document.isObject())
        parts.append({document.toObject(), DomNode::FrameDocument});
    for (const QJsonValue &root : json.value("shadowRoots"_L1).toArray())
        parts.append({root.toObject(), shadowLink(root.toObject())});
    for (const QJsonValue &pseudo : json.value("pseudoElements"_L1).toArray())
        parts.append({pseudo.toObject(), DomNode::PseudoElement});
    for (const QJsonValue &child : json.value("children"_L1).toArray())
        parts.append({child.toObject(), DomNode::Child});
    return parts;
}

} // namespace

void DomTree::setDocument(const QJsonObject &result)
{
    clear();
    QList<int> incomplete;
    m_document = add(result.value("root"_L1).toObject(), 0, DomNode::Child, &incomplete);
    emit documentReset();
    for (const int id : std::as_const(incomplete))
        emit childrenNeeded(id);
}

bool DomTree::handleEvent(const QString &method, const QJsonObject &params)
{
    const auto id = [&params](QLatin1StringView key) { return params.value(key).toInt(); };
    const auto object = [&params](QLatin1StringView key) { return params.value(key).toObject(); };

    if (method == "DOM.childNodeInserted"_L1)
        insert(object("node"_L1), id("parentNodeId"_L1), DomNode::Child, id("previousNodeId"_L1));
    else if (method == "DOM.childNodeRemoved"_L1)
        detach(id("parentNodeId"_L1), id("nodeId"_L1));
    else if (method == "DOM.childNodeCountUpdated"_L1)
        setChildCount(id("nodeId"_L1), id("childNodeCount"_L1));
    else if (method == "DOM.setChildNodes"_L1)
        setChildren(id("parentId"_L1), params.value("nodes"_L1).toArray());
    else if (method == "DOM.attributeModified"_L1)
        setAttribute(id("nodeId"_L1), params.value("name"_L1).toString(),
                     params.value("value"_L1).toString());
    else if (method == "DOM.attributeRemoved"_L1)
        removeAttribute(id("nodeId"_L1), params.value("name"_L1).toString());
    else if (method == "DOM.characterDataModified"_L1)
        setText(id("nodeId"_L1), params.value("characterData"_L1).toString());
    else if (method == "DOM.inlineStyleInvalidated"_L1)
        invalidateStyles(params.value("nodeIds"_L1).toArray());
    else if (method == "DOM.shadowRootPushed"_L1)
        insert(object("root"_L1), id("hostId"_L1), shadowLink(object("root"_L1)), 0);
    else if (method == "DOM.shadowRootPopped"_L1)
        detach(id("hostId"_L1), id("rootId"_L1));
    else if (method == "DOM.pseudoElementAdded"_L1)
        insert(object("pseudoElement"_L1), id("parentId"_L1), DomNode::PseudoElement, 0);
    else if (method == "DOM.pseudoElementRemoved"_L1)
        detach(id("parentId"_L1), id("pseudoElementId"_L1));
    else if (method == "DOM.documentUpdated"_L1) {
        clear();
        emit documentReset();
        emit documentNeeded();
    } else
        return false;
    return true;
}

void DomTree::setAttributes(int nodeId, const QJsonObject &result)
{
    const auto node = m_nodes.find(nodeId);
    const QJsonValue flat = result.value("attributes"_L1);
    if (node == m_nodes.end() || !flat.isArray())
        return;
    const QList<DomAttribute> attributes = attributesFrom(flat.toArray());
    if (node->attributes == attributes)
        return;
    node->attributes = attributes;
    emit attributesChanged(nodeId);
}

void DomTree::requestChildren(int nodeId)
{
    const DomNode *found = node(nodeId);
    if (found && !found->childrenKnown)
        emit childrenNeeded(nodeId);
}

const DomNode *DomTree::node(int nodeId) const
{
    const auto found = m_nodes.constFind(nodeId);
    return found == m_nodes.cend() ? nullptr : &*found;
}

int DomTree::parentOf(int nodeId) const
{
    const DomNode *found = node(nodeId);
    return found ? found->parent : 0;
}

bool DomTree::operator==(const DomTree &other) const
{
    return m_document == other.m_document && m_nodes == other.m_nodes;
}

void DomTree::clear()
{
    m_nodes.clear();
    m_backendIds.clear();
    m_document = 0;
}

// Adds a node with everything below it, but not to its parent's list. Returns its id, or 0
// when it has none or is already in the tree. Pages can be nested deeper than the stack allows,
// so this does not recurse.
int DomTree::add(const QJsonObject &json, int parent, DomNode::Link link, QList<int> *incomplete)
{
    struct Pending
    {
        QJsonObject json;
        int parent;
        DomNode::Link link;
    };

    int top = 0;
    QList<Pending> pending{{json, parent, link}};
    while (!pending.isEmpty()) {
        const Pending next = pending.takeLast();
        const DomNode node = nodeFrom(next.json, next.parent, next.link);
        if (node.id <= 0 || m_nodes.contains(node.id))
            continue;
        if (!node.childrenKnown)
            incomplete->append(node.id);
        m_nodes.insert(node.id, node);
        if (node.backendId != 0)
            m_backendIds.insert(node.backendId, node.id);
        if (top == 0) {
            top = node.id;
        } else {
            DomNode &above = m_nodes[node.parent];
            (node.link == DomNode::Child ? above.children : above.attached).append(node.id);
        }

        const QList<Part> parts = partsOf(next.json);
        for (auto part = parts.crbegin(); part != parts.crend(); ++part)
            pending.append({part->json, node.id, part->link});
    }
    return top;
}

// Removes a node with everything below it, but not from its parent's list.
QList<int> DomTree::remove(int nodeId)
{
    QList<int> removed{nodeId};
    for (qsizetype i = 0; i < removed.size(); ++i) {
        const DomNode node = m_nodes.take(removed.at(i));
        // The same node may be somewhere else already.
        if (m_backendIds.value(node.backendId) == node.id)
            m_backendIds.remove(node.backendId);
        removed += node.attached;
        removed += node.children;
    }
    return removed;
}

// Whether a node is the ancestor itself or somewhere below it.
bool DomTree::isInside(int nodeId, int ancestor) const
{
    for (int id = nodeId; id != 0; id = parentOf(id)) {
        if (id == ancestor)
            return true;
    }
    return false;
}

// A previous of 0 means first. Attached nodes are kept in the order of their kinds.
bool DomTree::insert(const QJsonObject &json, int parent, DomNode::Link link, int previous)
{
    const DomNode *above = node(parent);
    const int id = json.value("nodeId"_L1).toInt();
    if (!above || id <= 0 || isInside(parent, id))
        return false;
    if (link == DomNode::Child
        && (!above->childrenKnown || (previous != 0 && !above->children.contains(previous))
            || previous == id)) {
        return false;
    }

    // The browser removes a node before it inserts it elsewhere. If it ever doesn't, the last
    // word counts.
    if (m_nodes.contains(id))
        detach(parentOf(id), id);

    QList<int> incomplete;
    add(json, parent, link, &incomplete);
    DomNode &target = m_nodes[parent];
    if (link == DomNode::Child) {
        target.children.insert(previous == 0 ? 0 : target.children.indexOf(previous) + 1, id);
    } else {
        const auto place = std::find_if(target.attached.cbegin(), target.attached.cend(),
                                        [&](int other) { return m_nodes[other].link > link; });
        target.attached.insert(place, id);
    }
    emit childChanged(parent, id);
    for (const int missing : std::as_const(incomplete))
        emit childrenNeeded(missing);
    return true;
}

bool DomTree::detach(int parent, int nodeId)
{
    const DomNode *found = node(nodeId);
    if (!found || parent == 0 || found->parent != parent)
        return false;
    DomNode &above = m_nodes[parent];
    above.children.removeOne(nodeId);
    above.attached.removeOne(nodeId);
    emit nodesRemoved(remove(nodeId));
    emit childChanged(parent, nodeId);
    return true;
}

void DomTree::setChildren(int nodeId, const QJsonArray &children)
{
    const auto node = m_nodes.find(nodeId);
    if (node == m_nodes.end())
        return;
    QList<int> removed;
    for (const int child : std::exchange(node->children, {}))
        removed += remove(child);

    QList<int> incomplete;
    QList<int> ids;
    for (const QJsonValue &child : children) {
        if (const int id = add(child.toObject(), nodeId, DomNode::Child, &incomplete))
            ids.append(id);
    }
    DomNode &target = m_nodes[nodeId];
    target.children = ids;
    target.childrenKnown = true;

    // The answer to a request repeats nodes that were here before. Those are not gone.
    removed.removeIf([this](int id) { return m_nodes.contains(id); });
    if (!removed.isEmpty())
        emit nodesRemoved(removed);
    emit childrenReplaced(nodeId);
    for (const int missing : std::as_const(incomplete))
        emit childrenNeeded(missing);
}

// The browser sends only the count for nodes whose children it has not sent.
void DomTree::setChildCount(int nodeId, int count)
{
    const auto node = m_nodes.find(nodeId);
    if (node == m_nodes.end())
        return;
    if (count == 0) {
        if (!node->childrenKnown || !node->children.isEmpty())
            setChildren(nodeId, {});
        return;
    }
    if (node->childrenKnown && node->children.size() == count)
        return;

    QList<int> removed;
    for (const int child : std::exchange(node->children, {}))
        removed += remove(child);
    m_nodes[nodeId].childrenKnown = false;
    if (!removed.isEmpty())
        emit nodesRemoved(removed);
    emit childrenReplaced(nodeId);
    emit childrenNeeded(nodeId);
}

void DomTree::setAttribute(int nodeId, const QString &name, const QString &value)
{
    const auto node = m_nodes.find(nodeId);
    if (node == m_nodes.end() || name.isEmpty())
        return;
    const auto attribute = std::find_if(node->attributes.begin(), node->attributes.end(),
                                        [&](const DomAttribute &a) { return a.name == name; });
    if (attribute == node->attributes.end())
        node->attributes.append({name, value});
    else if (attribute->value != value)
        attribute->value = value;
    else
        return;
    emit attributesChanged(nodeId);
}

void DomTree::removeAttribute(int nodeId, const QString &name)
{
    const auto node = m_nodes.find(nodeId);
    if (node == m_nodes.end())
        return;
    if (node->attributes.removeIf([&](const DomAttribute &a) { return a.name == name; }) > 0)
        emit attributesChanged(nodeId);
}

void DomTree::setText(int nodeId, const QString &text)
{
    const auto node = m_nodes.find(nodeId);
    if (node == m_nodes.end() || node->value == text)
        return;
    node->value = text;
    emit childChanged(node->parent, nodeId);
}

void DomTree::invalidateStyles(const QJsonArray &nodeIds)
{
    QList<int> known;
    for (const QJsonValue &id : nodeIds) {
        if (m_nodes.contains(id.toInt()))
            known.append(id.toInt());
    }
    if (!known.isEmpty())
        emit inlineStylesInvalidated(known);
}

} // namespace wakaba
