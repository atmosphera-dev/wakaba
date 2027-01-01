// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "addressinput.h"

#include <QList>
#include <QString>

#include <algorithm>
#include <optional>

using namespace Qt::StringLiterals;

namespace wakaba {

namespace {

struct AddressParts
{
    QStringView scheme;
    QStringView authority;
    QStringView path;
    std::optional<QStringView> query;
    std::optional<QStringView> fragment;
};

struct HostAndPort
{
    QStringView host;
    std::optional<QStringView> port;
};

bool isAsciiLetter(QChar c)
{
    return (c >= u'a' && c <= u'z') || (c >= u'A' && c <= u'Z');
}

bool isAsciiDigit(QChar c)
{
    return c >= u'0' && c <= u'9';
}

bool isAsciiHexDigit(QChar c)
{
    return isAsciiDigit(c) || (c >= u'a' && c <= u'f') || (c >= u'A' && c <= u'F');
}

bool isScheme(QStringView text)
{
    return !text.isEmpty() && isAsciiLetter(text.front())
            && std::all_of(text.begin(), text.end(), [](QChar c) {
                   return isAsciiLetter(c) || isAsciiDigit(c) || c == u'+' || c == u'-'
                           || c == u'.';
               });
}

// Neither can be part of an address; typed spaces have to be escaped.
bool hasSpacesOrControls(QStringView text)
{
    return std::any_of(text.begin(), text.end(),
                       [](QChar c) { return c.isSpace() || c.category() == QChar::Other_Control; });
}

// Cuts everything from the first separator on out of rest and returns the part
// after the separator.
std::optional<QStringView> takeAfter(QStringView &rest, QChar separator)
{
    const qsizetype index = rest.indexOf(separator);
    if (index < 0)
        return std::nullopt;
    const QStringView after = rest.sliced(index + 1);
    rest = rest.first(index);
    return after;
}

AddressParts splitAddress(QStringView text)
{
    AddressParts parts;
    parts.fragment = takeAfter(text, u'#');
    parts.query = takeAfter(text, u'?');

    const qsizetype schemeEnd = text.indexOf(u"://");
    if (schemeEnd >= 0 && isScheme(text.first(schemeEnd))) {
        parts.scheme = text.first(schemeEnd);
        text = text.sliced(schemeEnd + 3);
    }

    const qsizetype pathStart = text.indexOf(u'/');
    parts.authority = pathStart < 0 ? text : text.first(pathStart);
    if (pathStart >= 0)
        parts.path = text.sliced(pathStart);
    return parts;
}

HostAndPort splitAuthority(QStringView authority)
{
    // The colons inside an IPv6 literal don't start a port.
    const qsizetype literalEnd = authority.startsWith(u'[') ? authority.indexOf(u']') : -1;
    const qsizetype colon = authority.indexOf(u':', literalEnd + 1);
    if (colon < 0)
        return {authority, std::nullopt};
    return {authority.first(colon), authority.sliced(colon + 1)};
}

std::optional<int> parsePort(QStringView text)
{
    if (text.isEmpty() || !std::all_of(text.begin(), text.end(), isAsciiDigit))
        return std::nullopt;
    bool ok = false;
    const ushort port = text.toUShort(&ok);
    return ok ? std::optional<int>(port) : std::nullopt;
}

bool isBracketedIpv6(QStringView host)
{
    if (host.size() < 4 || !host.startsWith(u'[') || !host.endsWith(u']'))
        return false;
    // QUrl checks the address itself, but also accepts other bracketed forms.
    const QStringView inner = host.sliced(1, host.size() - 2);
    return std::all_of(inner.begin(), inner.end(),
                       [](QChar c) { return isAsciiHexDigit(c) || c == u':' || c == u'.'; });
}

bool isHostNameText(QStringView host)
{
    const QList<uint> codePoints = host.toUcs4();
    return std::all_of(codePoints.begin(), codePoints.end(), [](uint c) {
        return QChar::isLetterOrNumber(c) || QChar::isMark(c) || c == u'-' || c == u'.';
    });
}

bool isAsciiLabel(QStringView label)
{
    return !label.isEmpty() && label.size() <= 63 && !label.startsWith(u'-')
            && !label.endsWith(u'-') && std::all_of(label.begin(), label.end(), [](QChar c) {
                   return isAsciiLetter(c) || isAsciiDigit(c) || c == u'-';
               });
}

// As the engine reads a part of an IPv4 address: also in hex or octal.
std::optional<quint64> ipv4Part(QStringView part)
{
    int base = 10;
    if (part.startsWith("0x"_L1, Qt::CaseInsensitive)) {
        base = 16;
        part = part.sliced(2);
        // That is 0.
        if (part.isEmpty())
            return 0;
    } else if (part.size() > 1 && part.startsWith(u'0')) {
        base = 8;
    }
    bool ok = false;
    const quint64 value = part.toULongLong(&ok, base);
    return ok ? std::optional(value) : std::nullopt;
}

// For the engine, a host whose last part is a number is an IPv4 address or nothing at all, like
// 192.168.1.300. It doesn't even try to open that.
bool isNumberWithoutAddress(const QList<QStringView> &labels)
{
    const QStringView last = labels.last();
    const bool isNumber = std::all_of(last.begin(), last.end(), isAsciiDigit) || ipv4Part(last);
    if (!isNumber)
        return false;
    if (labels.size() > 4)
        return true;
    for (qsizetype i = 0; i < labels.size(); ++i) {
        // The last one stands for all that are left out.
        const int bytes = i + 1 == labels.size() ? int(4 - i) : 1;
        const auto value = ipv4Part(labels.at(i));
        if (!value || *value >= (quint64(1) << (8 * bytes)))
            return true;
    }
    return false;
}

// Also covers IPv4 addresses, which are dot-separated labels too.
bool isHostName(QStringView host)
{
    if (!isHostNameText(host))
        return false;
    const QString ascii = QString::fromLatin1(QUrl::toAce(host.toString()));
    if (ascii.isEmpty() || ascii.size() > 253)
        return false;
    const QList<QStringView> labels = QStringView(ascii).split(u'.');
    return std::all_of(labels.begin(), labels.end(), isAsciiLabel)
            && !isNumberWithoutAddress(labels);
}

} // namespace

AddressResult parseAddress(QStringView text)
{
    text = text.trimmed();
    if (!text.isValidUtf16() || hasSpacesOrControls(text))
        return NotAnAddress{};

    const AddressParts parts = splitAddress(text);
    const HostAndPort authority = splitAuthority(parts.authority);
    if (!isBracketedIpv6(authority.host) && !isHostName(authority.host))
        return NotAnAddress{};

    QUrl url;
    url.setScheme(parts.scheme.isEmpty() ? QStringLiteral("http") : parts.scheme.toString());
    url.setHost(authority.host.toString());
    if (authority.port) {
        const std::optional<int> port = parsePort(*authority.port);
        if (!port)
            return NotAnAddress{};
        url.setPort(*port);
    }
    url.setPath(parts.path.toString(), QUrl::TolerantMode);
    if (parts.query)
        url.setQuery(parts.query->toString(), QUrl::TolerantMode);
    if (parts.fragment)
        url.setFragment(parts.fragment->toString(), QUrl::TolerantMode);

    if (!url.isValid() || url.host().isEmpty())
        return NotAnAddress{};
    return Address{url, !parts.scheme.isEmpty()};
}

} // namespace wakaba
