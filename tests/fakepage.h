// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QXmlStreamReader>

#include <algorithm>
#include <memory>
#include <vector>

// Stands in for a page in the browser: holds a tree, changes it, and describes both the way
// DevTools does. Pages are written as well-formed HTML. Three tags are special:
// <iframe> and <template> hold a document and a pattern, and <shadow-root mode="..."> becomes
// the shadow root of the element around it. The document of an <iframe sandbox=""> is not
// described, as with pages from other sites.
class FakePage
{
public:
    struct Event
    {
        QString method;
        QJsonObject params;
    };

    struct Node
    {
        int id = 0;
        int type = 0;
        QString name;
        QString value;
        bool svg = false;
        Node *parent = nullptr;
        QList<std::pair<QString, QString>> attributes;
        std::vector<std::unique_ptr<Node>> children;
        // templateContent, contentDocument or shadowRoots
        QString attachedAs;
        std::unique_ptr<Node> attached;
    };

    explicit FakePage(const QString &html)
    {
        m_document = make(9, QStringLiteral("#document"));
        parse(html, m_document.get());
    }

    static QString read(const QString &path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    }

    // The result of DOM.getDocument.
    QJsonObject document() const { return {{QStringLiteral("root"), describe(*m_document, true)}}; }

    QList<int> ids() const
    {
        QList<int> ids = m_nodes.keys();
        std::sort(ids.begin(), ids.end());
        return ids;
    }
    const Node *node(int id) const { return m_nodes.value(id); }
    // The id that stays the same when the browser gives new ones.
    static int backendIdOf(int id) { return id + 100000; }

    // The id of the first element with this tag, or 0.
    int find(const QString &name) const
    {
        for (const int id : ids()) {
            if (node(id)->type == 1 && node(id)->name == name)
                return id;
        }
        return 0;
    }
    // The id of the first text or comment with this in it, or 0.
    int findText(const QString &text) const
    {
        for (const int id : ids()) {
            if (node(id)->value.contains(text))
                return id;
        }
        return 0;
    }

    // Inserts everything in html before the child at place. The browser leaves out what is
    // inside inserted nodes, except a single text, unless whole is set.
    QList<Event> insert(int parentId, int place, const QString &html, bool whole = true)
    {
        Node *parent = m_nodes.value(parentId);
        std::unique_ptr<Node> holder = make(1, QStringLiteral("holder"));
        parse(html, holder.get());
        m_nodes.remove(holder->id);
        QList<Event> events;
        for (std::unique_ptr<Node> &child : holder->children) {
            const int previous = place > 0 ? parent->children.at(place - 1)->id : 0;
            child->parent = parent;
            const Node &added = *child;
            parent->children.insert(parent->children.begin() + place, std::move(child));
            events.append({QStringLiteral("DOM.childNodeInserted"),
                           {{QStringLiteral("parentNodeId"), parentId},
                            {QStringLiteral("previousNodeId"), previous},
                            {QStringLiteral("node"), describe(added, whole)}}});
            ++place;
        }
        return events;
    }
    Event remove(int id)
    {
        Node *parent = m_nodes.value(id)->parent;
        const auto child = std::find_if(parent->children.begin(), parent->children.end(),
                                        [id](const auto &other) { return other->id == id; });
        forget(**child);
        parent->children.erase(child);
        return {QStringLiteral("DOM.childNodeRemoved"),
                {{QStringLiteral("parentNodeId"), parent->id}, {QStringLiteral("nodeId"), id}}};
    }
    Event setAttribute(int id, const QString &name, const QString &value)
    {
        auto &attributes = m_nodes.value(id)->attributes;
        const auto found = std::find_if(attributes.begin(), attributes.end(),
                                        [&](const auto &pair) { return pair.first == name; });
        if (found == attributes.end())
            attributes.append({name, value});
        else
            found->second = value;
        return {QStringLiteral("DOM.attributeModified"),
                {{QStringLiteral("nodeId"), id},
                 {QStringLiteral("name"), name},
                 {QStringLiteral("value"), value}}};
    }
    Event removeAttribute(int id, const QString &name)
    {
        m_nodes.value(id)->attributes.removeIf(
                [&](const auto &pair) { return pair.first == name; });
        return {QStringLiteral("DOM.attributeRemoved"),
                {{QStringLiteral("nodeId"), id}, {QStringLiteral("name"), name}}};
    }
    Event setText(int id, const QString &text)
    {
        m_nodes.value(id)->value = text;
        return {QStringLiteral("DOM.characterDataModified"),
                {{QStringLiteral("nodeId"), id}, {QStringLiteral("characterData"), text}}};
    }
    // The answer to DOM.requestChildNodes.
    Event children(int id) const
    {
        QJsonArray nodes;
        for (const auto &child : node(id)->children)
            nodes.append(describe(*child, true));
        return {QStringLiteral("DOM.setChildNodes"),
                {{QStringLiteral("parentId"), id}, {QStringLiteral("nodes"), nodes}}};
    }

private:
    std::unique_ptr<Node> make(int type, const QString &name, const QString &value = {})
    {
        auto node = std::make_unique<Node>();
        node->id = ++m_lastId;
        node->type = type;
        node->name = name;
        node->value = value;
        m_nodes.insert(node->id, node.get());
        return node;
    }

    void forget(const Node &node)
    {
        m_nodes.remove(node.id);
        for (const auto &child : node.children)
            forget(*child);
        if (node.attached)
            forget(*node.attached);
    }

    static Node *append(Node *parent, std::unique_ptr<Node> child)
    {
        child->parent = parent;
        parent->children.push_back(std::move(child));
        return parent->children.back().get();
    }
    static Node *attach(Node *parent, const QString &as, std::unique_ptr<Node> node)
    {
        node->parent = parent;
        parent->attachedAs = as;
        parent->attached = std::move(node);
        return parent->attached.get();
    }

    void parse(const QString &html, Node *top)
    {
        // The reader wants one element around everything.
        const bool isPage = html.startsWith(QLatin1StringView("<!DOCTYPE"));
        QXmlStreamReader reader(isPage ? html
                                       : QStringLiteral("<x>") + html + QStringLiteral("</x>"));
        reader.setNamespaceProcessing(false);
        QList<Node *> open{top};
        bool skipped = isPage;
        while (!reader.atEnd()) {
            switch (reader.readNext()) {
            case QXmlStreamReader::DTD:
                append(open.last(), make(10, QStringLiteral("html")));
                break;
            case QXmlStreamReader::StartElement:
                if (skipped)
                    open.append(parseElement(reader, open.last()));
                skipped = true;
                break;
            case QXmlStreamReader::EndElement:
                if (open.size() > 1)
                    open.removeLast();
                break;
            case QXmlStreamReader::Characters:
                append(open.last(), make(3, QStringLiteral("#text"), reader.text().toString()));
                break;
            case QXmlStreamReader::Comment:
                append(open.last(), make(8, QStringLiteral("#comment"), reader.text().toString()));
                break;
            default:
                break;
            }
        }
        if (reader.hasError())
            qFatal("Bad test page: %s", qPrintable(reader.errorString()));
    }

    // Returns the node that takes what is inside the element.
    Node *parseElement(const QXmlStreamReader &reader, Node *parent)
    {
        const QString name = reader.qualifiedName().toString();
        if (name == QLatin1StringView("shadow-root")) {
            auto root = make(11, QStringLiteral("#document-fragment"));
            root->value = reader.attributes().value(QLatin1StringView("mode")).toString();
            return attach(parent, QStringLiteral("shadowRoots"), std::move(root));
        }
        Node *element = append(parent, make(1, name));
        element->svg = name == QLatin1StringView("svg") || parent->svg;
        for (const QXmlStreamAttribute &attribute : reader.attributes()) {
            element->attributes.append(
                    {attribute.qualifiedName().toString(), attribute.value().toString()});
        }
        const bool isOtherSite = reader.attributes().hasAttribute(QLatin1StringView("sandbox"));
        if (name == QLatin1StringView("iframe") && !isOtherSite) {
            return attach(element, QStringLiteral("contentDocument"),
                          make(9, QStringLiteral("#document")));
        }
        if (name == QLatin1StringView("template")) {
            return attach(element, QStringLiteral("templateContent"),
                          make(11, QStringLiteral("#document-fragment")));
        }
        return element;
    }

    static QJsonObject describe(const Node &node, bool whole)
    {
        const bool isElement = node.type == 1;
        const bool isShadow = node.parent && node.parent->attached.get() == &node
                && node.parent->attachedAs == QLatin1StringView("shadowRoots");
        QJsonObject json{
                {QStringLiteral("nodeId"), node.id},
                {QStringLiteral("backendNodeId"), backendIdOf(node.id)},
                {QStringLiteral("nodeType"), node.type},
                {QStringLiteral("nodeName"),
                 isElement && !node.svg ? node.name.toUpper() : node.name},
                {QStringLiteral("localName"), isElement ? node.name : QString()},
                {QStringLiteral("nodeValue"), isShadow ? QString() : node.value},
        };
        if (isShadow)
            json.insert(QStringLiteral("shadowRootType"), node.value);
        if (node.svg)
            json.insert(QStringLiteral("isSVG"), true);
        if (isElement) {
            QJsonArray attributes;
            for (const auto &[name, value] : node.attributes) {
                attributes.append(name);
                attributes.append(value);
            }
            json.insert(QStringLiteral("attributes"), attributes);
        }
        if (isElement || node.type == 9 || node.type == 11) {
            json.insert(QStringLiteral("childNodeCount"), int(node.children.size()));
            const bool onlyText = node.children.size() == 1 && node.children.front()->type == 3;
            if (whole || onlyText) {
                QJsonArray children;
                for (const auto &child : node.children)
                    children.append(describe(*child, whole));
                json.insert(QStringLiteral("children"), children);
            }
        }
        if (node.attached) {
            const QJsonObject attached = describe(*node.attached, whole);
            if (node.attachedAs == QLatin1StringView("shadowRoots"))
                json.insert(node.attachedAs, QJsonArray{attached});
            else
                json.insert(node.attachedAs, attached);
        }
        return json;
    }

    int m_lastId = 0;
    QHash<int, Node *> m_nodes;
    std::unique_ptr<Node> m_document;
};
