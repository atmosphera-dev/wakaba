// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "htmltext.h"

#include "writtentext.h"

#include <QSet>
#include <QStringDecoder>

#include <gumbo.h>

#include <algorithm>
#include <memory>
#include <numeric>
#include <tuple>
#include <utility>

namespace wakaba {

using namespace Qt::StringLiterals;

namespace {

using Node = HtmlText::Node;
using Range = HtmlText::Range;

constexpr QByteArrayView byteOrderMark("\xef\xbb\xbf");

QString nameOf(const GumboElement &element)
{
    if (element.tag != GUMBO_TAG_UNKNOWN && element.tag_namespace == GUMBO_NAMESPACE_HTML)
        return QString::fromLatin1(gumbo_normalized_tagname(element.tag));
    GumboStringPiece name = element.original_tag;
    gumbo_tag_from_original_text(&name);
    if (element.tag_namespace == GUMBO_NAMESPACE_SVG) {
        if (const char *known = gumbo_normalize_svg_tagname(&name))
            return QString::fromLatin1(known);
    }
    // The browser makes only these letters small, too.
    QString small = QString::fromUtf8(name.data, qsizetype(name.length));
    for (QChar &c : small) {
        if (c >= u'A' && c <= u'Z')
            c = c.toLower();
    }
    return small;
}

QString nameOf(const GumboAttribute &attribute)
{
    const auto name = QString::fromUtf8(attribute.name);
    const auto space = attribute.attr_namespace;
    const QString prefix = space == GUMBO_ATTR_NAMESPACE_XLINK ? u"xlink:"_s
            : space == GUMBO_ATTR_NAMESPACE_XML                ? u"xml:"_s
            : space == GUMBO_ATTR_NAMESPACE_XMLNS              ? u"xmlns:"_s
                                                               : QString();
    return prefix.isEmpty() || name == "xmlns"_L1 ? name : prefix + name;
}

// Texts in these are as they are written: "&amp;" is no "&" there.
bool isRaw(const Node &element)
{
    static const QSet<QString> names{u"script"_s,  u"style"_s,    u"xmp"_s,      u"iframe"_s,
                                     u"noembed"_s, u"noframes"_s, u"plaintext"_s};
    return element.space == Node::Html && names.contains(element.name);
}

// How the text at a place says something. Nothing when it doesn't say this.
std::optional<WrittenText> writtenAt(const QByteArray &text, Range place, WrittenText::Kind kind,
                                     const QString &value)
{
    WrittenText written(text.sliced(place.from, place.size()), kind);
    return written.value() == value ? std::optional(std::move(written)) : std::nullopt;
}

WrittenText::Kind kindOf(const QByteArray &written)
{
    return written.startsWith('"')     ? WrittenText::InDoubleQuotes
            : written.startsWith('\'') ? WrittenText::InSingleQuotes
                                       : WrittenText::WithoutQuotes;
}

// Without the quotes.
Range insideOf(Range written, WrittenText::Kind kind)
{
    return kind == WrittenText::WithoutQuotes ? written : Range{written.from + 1, written.to - 1};
}

class Reader
{
public:
    explicit Reader(const QByteArray &text) : m_text(text) { }

    QList<Node> read()
    {
        const qsizetype start = m_text.startsWith(byteOrderMark) ? byteOrderMark.size() : 0;
        GumboOptions options = kGumboDefaultOptions;
        options.max_errors = 0;
        const auto end = [&](GumboOutput *output) { gumbo_destroy_output(&options, output); };
        const std::unique_ptr<GumboOutput, decltype(end)> output(
                gumbo_parse_with_options(&options, m_text.constData() + start,
                                         size_t(m_text.size() - start)),
                end);
        if (!output)
            return {};
        struct Pending
        {
            const GumboNode *node;
            int parent;
        };
        QList<Pending> pending{{output->document, -1}};
        while (!pending.isEmpty()) {
            const Pending next = pending.takeLast();
            const auto index = int(m_nodes.size());
            m_nodes.append(nodeFrom(*next.node, next.parent));
            if (next.parent >= 0)
                m_nodes[next.parent].children.append(index);
            const GumboVector *children = childrenOf(*next.node);
            for (auto i = children ? children->length : 0; i > 0; --i)
                pending.append({static_cast<const GumboNode *>(children->data[i - 1]), index});
        }
        dropSharedPlaces();
        return std::move(m_nodes);
    }

private:
    static const GumboVector *childrenOf(const GumboNode &node)
    {
        return node.type == GUMBO_NODE_DOCUMENT ? &node.v.document.children
                : node.type == GUMBO_NODE_ELEMENT || node.type == GUMBO_NODE_TEMPLATE
                ? &node.v.element.children
                : nullptr;
    }

    Range rangeOf(const GumboStringPiece &piece) const
    {
        const char *begin = m_text.constData();
        const char *end = begin + m_text.size();
        // What the browser adds has no text, or an empty one of its own.
        if (!piece.data || piece.length == 0 || piece.data < begin
            || piece.data + piece.length > end)
            return {};
        return {piece.data - begin, qsizetype(piece.data + piece.length - begin)};
    }

    Node nodeFrom(const GumboNode &node, int parent) const
    {
        if (node.type == GUMBO_NODE_DOCUMENT)
            return {.type = DomNode::Document,
                    .name = QString::fromUtf8(node.v.document.has_doctype ? node.v.document.name
                                                                          : "")};
        if (node.type == GUMBO_NODE_ELEMENT || node.type == GUMBO_NODE_TEMPLATE)
            return elementFrom(node.v.element, parent);
        return {.type = node.type == GUMBO_NODE_COMMENT ? DomNode::Comment : DomNode::Text,
                .parent = parent,
                .value = fromUtf8(node.v.text.text),
                .place = node.type == GUMBO_NODE_COMMENT ? Range()
                                                         : rangeOf(node.v.text.original_text)};
    }

    Node elementFrom(const GumboElement &element, int parent) const
    {
        Node result{.type = DomNode::Element,
                    .parent = parent,
                    .name = nameOf(element),
                    .place = rangeOf(element.original_tag),
                    .space = element.tag_namespace == GUMBO_NAMESPACE_SVG     ? Node::Svg
                            : element.tag_namespace == GUMBO_NAMESPACE_MATHML ? Node::MathMl
                                                                              : Node::Html};
        for (unsigned i = 0; i < element.attributes.length; ++i) {
            const auto &attribute =
                    *static_cast<const GumboAttribute *>(element.attributes.data[i]);
            const Range name = rangeOf(attribute.original_name);
            const Range value = rangeOf(attribute.original_value);
            // Those of a second <html> or <body> go to the first one. They are somewhere else.
            const bool isHere =
                    !name.isEmpty() && name.from >= result.place.from && name.to <= result.place.to;
            // Without a value, Gumbo says the name again.
            const bool hasValue = isHere && value.from >= name.to;
            result.attributes.append({.name = nameOf(attribute),
                                      .value = fromUtf8(attribute.value),
                                      .place = !isHere   ? Range()
                                              : hasValue ? Range{name.from, value.to}
                                                         : name,
                                      .written = hasValue ? value : Range()});
        }
        return result;
    }

    // To repair a page, the browser makes several elements of one tag. A change would be one of
    // them all.
    void dropSharedPlaces()
    {
        QHash<qsizetype, int> uses;
        for (const Node &node : std::as_const(m_nodes)) {
            if (node.type == DomNode::Element && !node.place.isEmpty())
                ++uses[node.place.from];
        }
        for (Node &node : m_nodes) {
            if (node.type == DomNode::Element && uses.value(node.place.from) > 1)
                node.place = {};
        }
    }

    const QByteArray &m_text;
    QList<Node> m_nodes;
};

QList<int> childrenOf(const DomTree &page, int nodeId)
{
    const DomNode *node = page.node(nodeId);
    if (!node)
        return {};
    for (const int attached : node->attached) {
        const DomNode *content = page.node(attached);
        if (content && content->link == DomNode::TemplateContent)
            return content->children;
    }
    QList<int> children = node->children;
    // It belongs to the document here.
    children.removeIf([&](int id) {
        const DomNode *child = page.node(id);
        return !child || child->type == DomNode::Doctype;
    });
    return children;
}

QString valueOf(const DomNode &node)
{
    return node.value.isNull() ? u""_s : node.value;
}

// Everything that the node says itself.
template <typename AnyNode>
QString wordsOf(const AnyNode &node)
{
    QString words = QString::number(node.type) + u' ' + node.value;
    if (node.type == DomNode::Element)
        words += node.name;
    for (const auto &attribute : node.attributes)
        words += QChar(0) + attribute.name + QChar(0) + attribute.value;
    return words;
}

// What each node says with everything in it, as a number.
template <typename Ids, typename NodeAt, typename ChildrenOf>
QHash<int, size_t> wholes(const Ids &fromTheTop, NodeAt nodeAt, ChildrenOf childrenOf)
{
    QHash<int, size_t> result;
    for (auto id = fromTheTop.crbegin(); id != fromTheTop.crend(); ++id) {
        size_t whole = qHash(wordsOf(*nodeAt(*id)));
        for (const int child : childrenOf(*id))
            whole = qHashMulti(whole, result.value(child));
        result.insert(*id, whole);
    }
    return result;
}

// Takes those out of both lists that say the same, and pairs them in their order. Only where there
// are as many here as there: otherwise nobody knows which one is new.
template <typename Here, typename There>
void pairEqual(QList<int> &ids, QList<int> &own, There there, Here here,
               QList<std::pair<int, int>> &pairs)
{
    QHash<decltype(here(0)), QList<int>> byWords;
    QHash<decltype(here(0)), QList<int>> ownByWords;
    for (const int id : std::as_const(ids))
        byWords[there(id)] << id;
    for (const int index : std::as_const(own))
        ownByWords[here(index)] << index;
    QSet<int> paired;
    QSet<int> ownPaired;
    for (auto it = byWords.cbegin(); it != byWords.cend(); ++it) {
        const QList<int> same = ownByWords.value(it.key());
        if (same.size() != it->size())
            continue;
        for (qsizetype i = 0; i < same.size(); ++i) {
            pairs.append({it->at(i), same.at(i)});
            paired << it->at(i);
            ownPaired << same.at(i);
        }
    }
    ids.removeIf([&](int id) { return paired.contains(id); });
    own.removeIf([&](int index) { return ownPaired.contains(index); });
}

QStringList otherAttributes(const DomNode &page, const Node &text)
{
    QHash<QString, QString> here;
    for (const DomAttribute &attribute : page.attributes)
        here.insert(attribute.name, attribute.value);
    QStringList others;
    for (const auto &attribute : text.attributes) {
        const auto found = here.constFind(attribute.name);
        if (found == here.cend() || *found != attribute.value)
            others << attribute.name;
        here.remove(attribute.name);
    }
    return others + here.keys();
}

} // namespace

HtmlText::HtmlText(const QByteArray &text) : m_text(text)
{
    QStringDecoder decoder(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
    const QString all = decoder(text);
    Q_UNUSED(all)
    if (!decoder.hasError())
        m_nodes = Reader(m_text).read();
}

QHash<int, HtmlText::Pair> HtmlText::pairedWith(const DomTree &page) const
{
    QHash<int, Pair> pairs;
    if (!isReadable() || !page.node(page.document()))
        return pairs;
    const auto nodeAt = [&](int id) { return page.node(id); };
    const auto ownAt = [this](int index) { return &m_nodes.at(index); };
    QList<int> allIds{page.document()};
    for (qsizetype i = 0; i < allIds.size(); ++i)
        allIds += childrenOf(page, allIds.at(i));
    QList<int> allOwn(m_nodes.size());
    std::iota(allOwn.begin(), allOwn.end(), 0);
    const auto wholePage = wholes(allIds, nodeAt, [&](int id) { return childrenOf(page, id); });
    const auto wholeText = wholes(allOwn, ownAt, [&](int index) { return ownAt(index)->children; });

    QList<std::pair<int, int>> unsure;
    QList<std::pair<int, int>> pending{{page.document(), 0}};
    while (!pending.isEmpty()) {
        const auto [id, index] = pending.takeLast();
        const DomNode &there = *page.node(id);
        const Node &here = m_nodes.at(index);
        if (there.type == DomNode::Element || valueOf(there) == here.value)
            pairs.insert(id, {index, otherAttributes(there, here)});

        QList<int> ids = childrenOf(page, id);
        QList<int> own = here.children;
        // What is equal with all that is in it can't be mistaken.
        pairEqual(
                ids, own, [&](int a) { return wholePage.value(a); },
                [&](int b) { return wholeText.value(b); }, pending);
        // A script did something to the others, or to what is in them.
        const qsizetype sure = pending.size();
        pairEqual(
                ids, own, [&](int a) { return wordsOf(*nodeAt(a)); },
                [&](int b) { return wordsOf(*ownAt(b)); }, pending);
        pairEqual(
                ids, own, [&](int a) { return nodeAt(a)->name; },
                [&](int b) { return ownAt(b)->name; }, pending);
        unsure += pending.sliced(sure);
    }
    // One may have gone, and another one like it have come. Then nothing in them is the same.
    for (auto it = unsure.crbegin(); it != unsure.crend(); ++it) {
        static const QSet<QString> onlyOnes{u"html"_s, u"head"_s, u"body"_s};
        const QList<int> ids = childrenOf(page, it->first);
        const bool isKnown = onlyOnes.contains(page.node(it->first)->name)
                || std::ranges::any_of(ids, [&](int id) { return pairs.contains(id); });
        if (!isKnown)
            pairs.remove(it->first);
    }
    return pairs;
}

bool HtmlText::canChange(int node, const QString &attribute) const
{
    if (node < 0 || node >= m_nodes.size())
        return false;
    const auto &attributes = m_nodes.at(node).attributes;
    const auto known = std::ranges::find(attributes, attribute, &Attribute::name);
    const QString value = attribute.isEmpty() ? m_nodes.at(node).value
            : known != attributes.cend()      ? known->value
                                              : QString();
    return changeFor({node, attribute, value}).has_value();
}

std::optional<HtmlText::Change> HtmlText::changeFor(const Edit &edit) const
{
    if (edit.node < 0 || edit.node >= m_nodes.size())
        return std::nullopt;
    const Node &node = m_nodes.at(edit.node);
    if (node.place.isEmpty())
        return std::nullopt;
    if (node.type == DomNode::Element)
        return edit.attribute.isEmpty() ? std::nullopt : changeOfAttribute(node, edit);
    if (node.type != DomNode::Text || !edit.attribute.isEmpty() || !edit.value)
        return std::nullopt;
    const auto written = writtenAt(
            m_text, node.place,
            isRaw(m_nodes.at(node.parent)) ? WrittenText::Raw : WrittenText::Text, node.value);
    return written ? std::optional(Change{node.place, written->withValue(*edit.value)})
                   : std::nullopt;
}

std::optional<HtmlText::Change> HtmlText::changeOfAttribute(const Node &node,
                                                            const Edit &edit) const
{
    const auto known = std::ranges::find(node.attributes, edit.attribute, &Attribute::name);
    if (known == node.attributes.cend()) {
        // Behind the last one, or behind the name of the element.
        qsizetype end = node.place.from + 1;
        while (end < node.place.to && !QByteArrayView(" \t\n\r\f/>").contains(m_text.at(end)))
            ++end;
        for (const Attribute &attribute : node.attributes)
            end = std::max(end, attribute.place.to);
        return Change{{end, end},
                      edit.value ? ' ' + edit.attribute.toUtf8() + '='
                                      + WrittenText::quoted(*edit.value)
                                 : QByteArray(),
                      true};
    }
    if (known->place.isEmpty())
        return std::nullopt;
    if (!edit.value) {
        qsizetype from = known->place.from;
        while (from > node.place.from && QByteArrayView(" \t\n\r\f").contains(m_text.at(from - 1)))
            --from;
        return Change{{from, known->place.to}, {}};
    }
    if (known->written.isEmpty()) {
        return Change{{known->place.to, known->place.to},
                      edit.value->isEmpty() ? QByteArray()
                                            : '=' + WrittenText::quoted(*edit.value)};
    }
    const auto kind = kindOf(m_text.sliced(known->written.from, known->written.size()));
    const Range inside = insideOf(known->written, kind);
    const auto written = writtenAt(m_text, inside, kind, known->value);
    if (!written)
        return std::nullopt;
    if (kind == WrittenText::WithoutQuotes && !WrittenText::worksWithoutQuotes(*edit.value))
        return Change{known->written, WrittenText::quoted(*edit.value)};
    return Change{inside, written->withValue(*edit.value)};
}

std::optional<QByteArray> HtmlText::withEdits(const QList<Edit> &edits) const
{
    QList<Change> changes;
    for (const Edit &edit : edits) {
        const auto change = changeFor(edit);
        if (!change)
            return std::nullopt;
        changes << *change;
    }
    // From the end, so that the places before stay where they are. A new attribute comes behind a
    // value that the last one gets, and that value behind what is taken away there.
    std::ranges::stable_sort(changes, {}, [](const Change &change) {
        return std::tuple(change.place.from, change.isNewAttribute, change.place.to);
    });
    QByteArray result = m_text;
    for (auto change = changes.crbegin(); change != changes.crend(); ++change)
        result.replace(change->place.from, change->place.size(), change->text);
    return isThisWith(HtmlText(result), edits) ? std::optional(result) : std::nullopt;
}

// Whether a text is this page with just these edits.
bool HtmlText::isThisWith(const HtmlText &result, const QList<Edit> &edits) const
{
    QList<Node> expected = m_nodes;
    for (const Edit &edit : edits) {
        Node &node = expected[edit.node];
        if (edit.attribute.isEmpty()) {
            node.value = *edit.value;
            continue;
        }
        const auto known = std::ranges::find(node.attributes, edit.attribute, &Attribute::name);
        if (!edit.value)
            node.attributes.removeIf(
                    [&](const Attribute &attribute) { return attribute.name == edit.attribute; });
        else if (known != node.attributes.end())
            known->value = *edit.value;
        else
            node.attributes.append({.name = edit.attribute, .value = *edit.value});
    }

    QList<std::pair<int, int>> pending{{0, 0}};
    if (!result.isReadable())
        return false;
    while (!pending.isEmpty()) {
        const auto [ours, theirs] = pending.takeLast();
        const Node &wanted = expected.at(ours);
        const Node &found = result.m_nodes.at(theirs);
        if (wordsOf(wanted) != wordsOf(found) || wanted.name != found.name
            || wanted.space != found.space)
            return false;
        // A text with nothing in it isn't there when the page is read again.
        QList<int> children = wanted.children;
        children.removeIf([&](int child) {
            return expected.at(child).type == DomNode::Text && expected.at(child).value.isEmpty();
        });
        if (children.size() != found.children.size())
            return false;
        for (qsizetype i = 0; i < children.size(); ++i)
            pending.append({children.at(i), found.children.at(i)});
    }
    return true;
}

} // namespace wakaba
