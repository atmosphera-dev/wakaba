// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sourcetidy.h"

#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <iterator>

namespace wakaba {

using namespace Qt::StringLiterals;

namespace {

bool isHtmlElement(const DomNode &node)
{
    return node.type == DomNode::Element && !node.svg;
}

// The white space of HTML. A no-break space is not part of it.
bool isHtmlSpace(QChar c)
{
    return c == u' ' || c == u'\n' || c == u'\t' || c == u'\r' || c == u'\f';
}

QString tag(const QString &name)
{
    return u'<' + name + u'>';
}

} // namespace

bool foldsAtFirst(const DomNode &node)
{
    if (node.type == DomNode::Comment || node.link == DomNode::FrameDocument)
        return true;
    static const QSet<QString> names{u"head"_s, u"script"_s,   u"style"_s,
                                     u"svg"_s,  u"noscript"_s, u"template"_s};
    return node.type == DomNode::Element && names.contains(node.name);
}

bool isWrapper(const DomTree &tree, const DomNode &node)
{
    if (!isHtmlElement(node) || (node.name != "div"_L1 && node.name != "span"_L1))
        return false;
    const bool hasShadow =
            std::any_of(node.attached.cbegin(), node.attached.cend(),
                        [&tree](int id) { return tree.node(id)->link == DomNode::ShadowRoot; });
    if (hasShadow || !node.childrenKnown)
        return false;

    int elements = 0;
    for (const int id : node.children) {
        const DomNode *child = tree.node(id);
        if (child->type == DomNode::Element)
            ++elements;
        else if (child->type != DomNode::Text || !isWhiteSpace(child->value))
            return false;
        if (elements > 1)
            return false;
    }
    return elements == 1;
}

bool isShownAttribute(const DomNode &node, const QString &name)
{
    // Whoever opened a picture's code wants to see it.
    if (node.svg)
        return true;
    static const QSet<QString> names{u"href"_s, u"src"_s,         u"alt"_s,  u"style"_s,
                                     u"type"_s, u"placeholder"_s, u"value"_s};
    return names.contains(name);
}

qsizetype shownLength(const DomNode &node, const DomAttribute &attribute)
{
    constexpr qsizetype longest = 160;
    constexpr qsizetype beginning = 60;
    const bool isLong = attribute.value.size() > longest;
    // Styles are what the kid changes, and a picture's code is long by nature. A file inside
    // the page never says anything.
    const bool isFile = attribute.value.startsWith("data:"_L1);
    return isLong && (isFile || (!node.svg && attribute.name != "style"_L1))
            ? beginning
            : attribute.value.size();
}

bool keepsWhiteSpace(const DomNode &node)
{
    static const QSet<QString> names{u"pre"_s, u"textarea"_s, u"listing"_s};
    return isHtmlElement(node) && (names.contains(node.name) || holdsRawText(node));
}

bool holdsRawText(const DomNode &node)
{
    // The list of the HTML standard, for a browser that runs scripts.
    static const QSet<QString> names{u"style"_s,   u"script"_s,   u"xmp"_s,       u"iframe"_s,
                                     u"noembed"_s, u"noframes"_s, u"plaintext"_s, u"noscript"_s};
    return isHtmlElement(node) && names.contains(node.name);
}

bool isEditableText(const DomTree &tree, const DomNode &node)
{
    const DomNode *parent = tree.node(node.parent);
    return node.type == DomNode::Text && parent
            && !holdsRawText(*parent)
            // Also those in a picture.
            && parent->name != "script"_L1 && parent->name != "style"_L1;
}

bool isEditableAttribute(const QString &name)
{
    return name.compare("style"_L1, Qt::CaseInsensitive) != 0
            && !name.startsWith("on"_L1, Qt::CaseInsensitive);
}

bool isAddressAttribute(const QString &name)
{
    return name == "href"_L1 || name == "src"_L1;
}

bool isBareScheme(const QString &address)
{
    static const QRegularExpression bare(u"^\\s*https?:/*\\s*$"_s,
                                         QRegularExpression::CaseInsensitiveOption);
    return bare.match(address).hasMatch();
}

bool isVoid(const DomNode &node)
{
    static const QSet<QString> names{
            u"area"_s,  u"base"_s,  u"basefont"_s, u"bgsound"_s, u"br"_s,    u"col"_s,
            u"embed"_s, u"frame"_s, u"hr"_s,       u"img"_s,     u"input"_s, u"keygen"_s,
            u"link"_s,  u"meta"_s,  u"param"_s,    u"source"_s,  u"track"_s, u"wbr"_s,
    };
    return isHtmlElement(node) && names.contains(node.name);
}

bool isWhiteSpace(const QString &text)
{
    return std::all_of(text.cbegin(), text.cend(), isHtmlSpace);
}

std::pair<qsizetype, qsizetype> wordsIn(const QString &text)
{
    const auto first = std::find_if_not(text.cbegin(), text.cend(), isHtmlSpace);
    const auto last =
            std::find_if_not(text.crbegin(), std::make_reverse_iterator(first), isHtmlSpace);
    return {first - text.cbegin(), last.base() - first};
}

QString withSingleSpaces(const QString &text)
{
    QString result;
    result.reserve(text.size());
    bool inSpace = false;
    for (const QChar c : text) {
        const bool space = isHtmlSpace(c);
        if (!space)
            result += c;
        else if (!inSpace)
            result += u' ';
        inSpace = space;
    }
    return result;
}

QString withTyped(const QString &text, const QString &typed)
{
    const QString shown = withSingleSpaces(text);
    const qsizetype shorter = std::min(shown.size(), typed.size());
    qsizetype head = 0;
    while (head < shorter && shown.at(head) == typed.at(head))
        ++head;
    qsizetype tail = 0;
    while (tail < shorter - head
           && shown.at(shown.size() - 1 - tail) == typed.at(typed.size() - 1 - tail))
        ++tail;

    // Where the letter with this number of the shown text is in the real one.
    const auto placeOf = [&](qsizetype number) {
        qsizetype place = 0;
        for (qsizetype i = 0; i < number; ++i) {
            const bool space = isHtmlSpace(text.at(place++));
            while (space && place < text.size() && isHtmlSpace(text.at(place)))
                ++place;
        }
        return place;
    };
    return text.first(placeOf(head)) + typed.sliced(head, typed.size() - head - tail)
            + text.sliced(placeOf(shown.size() - tail));
}

QString asTyped(const QString &text)
{
    QString result = text;
    for (QChar &letter : result) {
        if (isHtmlSpace(letter))
            letter = u' ';
    }
    for (const qsizetype end : {qsizetype(0), result.size() - 1}) {
        if (!result.isEmpty() && result.at(end) == u' ')
            result[end] = QChar(QChar::Nbsp);
    }
    return result;
}

QString escapedText(const QString &text)
{
    QString result;
    result.reserve(text.size());
    for (const QChar c : text) {
        if (c == u'&')
            result += "&amp;"_L1;
        else if (c == QChar::Nbsp)
            result += "&nbsp;"_L1;
        else if (c == u'<')
            result += "&lt;"_L1;
        else if (c == u'>')
            result += "&gt;"_L1;
        else
            result += c;
    }
    return result;
}

QString escapedAttribute(const QString &value)
{
    return escapedText(value).replace(u'"', "&quot;"_L1);
}

QString foldLabel(const DomNode &node)
{
    if (node.type == DomNode::Comment)
        return u"comment"_s;
    if (node.link == DomNode::FrameDocument)
        return u"page inside <iframe>"_s;
    static const QHash<QString, QString> contents{
            {u"head"_s, u"page information"_s},  {u"script"_s, u"program code"_s},
            {u"style"_s, u"style rules"_s},      {u"svg"_s, u"picture code"_s},
            {u"noscript"_s, u"spare content"_s}, {u"template"_s, u"hidden pattern"_s},
    };
    return tag(node.name) + u' ' + contents.value(node.name);
}

QString wrapperLabel(const QStringList &names)
{
    QStringList different = names;
    different.removeDuplicates();
    std::transform(different.cbegin(), different.cend(), different.begin(), tag);
    const QString tags = different.join(" and "_L1);
    return names.size() == 1 ? tags + " around this"_L1
                             : QString::number(names.size()) + u' ' + tags + " around this"_L1;
}

} // namespace wakaba
