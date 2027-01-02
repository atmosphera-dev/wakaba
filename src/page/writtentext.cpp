// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "writtentext.h"

#include <QHash>
#include <QStringDecoder>

#include <gumbo.h>

#include <algorithm>

namespace wakaba {

using namespace Qt::StringLiterals;

namespace {

bool isLetterOrDigit(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

// How many bytes a character has that begins with this one.
qsizetype sizeOfCharacter(char first)
{
    const auto byte = uchar(first);
    return byte < 0x80 ? 1 : byte < 0xe0 ? 2 : byte < 0xf0 ? 3 : 4;
}

// What something like "&eacute;" stands for. There are more than 2000 of them, and some count
// without ";", so the parser that reads the page is asked.
QString meaningOf(const QByteArray &reference, bool inAttribute)
{
    const QByteArray page = inAttribute ? "<p a=\"" + reference + "\">" : "<p>" + reference;
    GumboOptions options = kGumboDefaultOptions;
    options.max_errors = 0;
    GumboOutput *output = gumbo_parse_with_options(&options, page.constData(), size_t(page.size()));
    const auto last = [](const GumboNode *node) {
        const GumboVector &children = node->v.element.children;
        return children.length == 0
                ? nullptr
                : static_cast<const GumboNode *>(children.data[children.length - 1]);
    };
    // <html>, <body>, <p>.
    const GumboNode *paragraph = last(last(output->root));
    QString result;
    if (inAttribute) {
        if (const auto *a = gumbo_get_attribute(&paragraph->v.element.attributes, "a"))
            result = fromUtf8(a->value);
    } else if (const GumboNode *text = last(paragraph)) {
        result = fromUtf8(text->v.text.text);
    }
    gumbo_destroy_output(&options, output);
    return result;
}

} // namespace

QString fromUtf8(QByteArrayView text)
{
    return QStringDecoder(QStringDecoder::Utf8, QStringDecoder::Flag::ConvertInitialBom)(text);
}

WrittenText::WrittenText(const QByteArray &written, Kind kind) : m_written(written), m_kind(kind)
{
    const bool isAttribute = kind != Text && kind != Raw;
    QHash<QByteArray, QString> meanings;
    for (qsizetype at = 0; at < written.size();) {
        if (written.at(at) == '\r') {
            const bool isPair = at + 1 < written.size() && written.at(at + 1) == '\n';
            m_parts.append({at, at + (isPair ? 2 : 1), u"\n"_s});
        } else if (written.at(at) == '&' && kind != Raw) {
            qsizetype end = at + 1;
            if (end < written.size() && written.at(end) == '#')
                ++end;
            while (end < written.size() && isLetterOrDigit(written.at(end)))
                ++end;
            const bool isClosed = end < written.size() && written.at(end) == ';';
            end += isClosed;
            QByteArray reference = written.sliced(at, end - at);
            // In an address, "&copy=1" is no sign for copyright.
            const bool isParameter = isAttribute && end < written.size() && written.at(end) == '=';
            if (isParameter)
                reference += '=';
            if (!meanings.contains(reference))
                meanings.insert(reference, meaningOf(reference, isAttribute));
            QString meaning = meanings.value(reference);
            if (isParameter)
                meaning.chop(1);
            m_parts.append({at, end, meaning, !isClosed});
        } else {
            const qsizetype end = std::min(at + sizeOfCharacter(written.at(at)), written.size());
            m_parts.append({at, end, fromUtf8(written.sliced(at, end - at))});
        }
        at = m_parts.last().to;
    }
}

QString WrittenText::value() const
{
    QString value;
    for (const Part &part : m_parts)
        value += part.text;
    // Nothing is a value too.
    return value.isNull() ? u""_s : value;
}

QByteArray WrittenText::withValue(const QString &value) const
{
    qsizetype first = 0;
    qsizetype begin = 0;
    while (first < m_parts.size()
           && QStringView(value).sliced(begin).startsWith(m_parts.at(first).text))
        begin += m_parts.at(first++).text.size();
    if (first == m_parts.size() && begin == value.size())
        return m_written;
    // What is in front must not get another meaning from what comes now: "&" from a name, or the end
    // of a line from another one.
    const auto needsMore = [&](const Part &part) {
        const bool isHalfEnd = m_written.at(part.to - 1) == '\r';
        return part.open || (isHalfEnd && begin < value.size() && value.at(begin) == u'\n');
    };
    while (first > 0 && needsMore(m_parts.at(first - 1)))
        begin -= m_parts.at(--first).text.size();

    qsizetype last = m_parts.size();
    qsizetype end = value.size();
    while (last > first
           && QStringView(value).sliced(begin, end - begin).endsWith(m_parts.at(last - 1).text))
        end -= m_parts.at(--last).text.size();

    const qsizetype from = first == m_parts.size() ? m_written.size() : m_parts.at(first).from;
    const qsizetype to = last == m_parts.size() ? m_written.size() : m_parts.at(last).from;
    return m_written.first(from) + escaped(value.sliced(begin, end - begin), m_kind)
            + m_written.sliced(to);
}

bool WrittenText::worksWithoutQuotes(const QString &value)
{
    return !value.isEmpty() && std::ranges::none_of(value, [](QChar c) {
        return u" \t\n\r\f\"'=<>`"_s.contains(c);
    });
}

QByteArray WrittenText::quoted(const QString &value)
{
    return '"' + escaped(value, InDoubleQuotes) + '"';
}

QByteArray WrittenText::escaped(const QString &value, Kind kind)
{
    if (kind == Raw)
        return value.toUtf8();
    QString result;
    for (const QChar c : value) {
        if (c == u'&')
            result += u"&amp;"_s;
        else if (c == u'<' && kind == Text)
            result += u"&lt;"_s;
        else if (c == u'"' && kind == InDoubleQuotes)
            result += u"&quot;"_s;
        else if (c == u'\'' && kind == InSingleQuotes)
            result += u"&#39;"_s;
        // It would be the end of a line.
        else if (c == u'\r')
            result += u"&#13;"_s;
        // Nobody could tell it from a space.
        else if (c == QChar(0xa0))
            result += u"&nbsp;"_s;
        else
            result += c;
    }
    return result.toUtf8();
}

} // namespace wakaba
