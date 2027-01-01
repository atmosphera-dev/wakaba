// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "inlinestyle.h"

#include <QList>

#include <algorithm>

namespace wakaba {

using namespace Qt::StringLiterals;

namespace {

// One piece between semicolons; the positions point into the text.
struct Declaration
{
    // Lower case. Empty for a mistake.
    QString name;
    qsizetype start = 0;
    qsizetype end = 0; // where its semicolon is, or the end of the text
    qsizetype valueStart = 0;
    qsizetype valueEnd = 0;
    bool important = false;
    // Only spaces and comments.
    bool blank = false;
};

// Returns the position after the string or comment that starts here, or the same position.
qsizetype skipQuoted(QStringView text, qsizetype at)
{
    if (text.sliced(at).startsWith("/*"_L1)) {
        const qsizetype end = text.indexOf("*/"_L1, at + 2);
        return end < 0 ? text.size() : end + 2;
    }
    const QChar quote = text[at];
    if (quote != u'"' && quote != u'\'')
        return at;
    for (++at; at < text.size() && text[at] != quote; ++at) {
        if (text[at] == u'\\')
            ++at;
    }
    return std::min(at + 1, text.size());
}

// A comment that is still open would swallow whatever is written after it.
QString withCommentClosed(const QString &text)
{
    qsizetype at = 0;
    while (at < text.size()) {
        const qsizetype after = skipQuoted(text, at);
        if (after == at) {
            at += text[at] == u'\\' ? 2 : 1;
            continue;
        }
        if (text[at] == u'/' && text.indexOf("*/"_L1, at + 2) < 0)
            return text + "*/"_L1;
        at = after;
    }
    return text;
}

qsizetype skipTrivia(QStringView text, qsizetype at)
{
    while (at < text.size()) {
        if (text[at].isSpace())
            ++at;
        else if (text.sliced(at).startsWith("/*"_L1))
            at = skipQuoted(text, at);
        else
            break;
    }
    return at;
}

bool nameCharacter(QChar character)
{
    return (character >= u'a' && character <= u'z')
            || (character >= u'A' && character <= u'Z')
            || (character >= u'0' && character <= u'9') || character == u'-' || character == u'_';
}

Declaration readDeclaration(QStringView text, qsizetype start, qsizetype end)
{
    Declaration declaration;
    declaration.start = start;
    declaration.end = end;
    const QStringView piece = text.sliced(start, end - start);
    qsizetype at = skipTrivia(piece, 0);
    declaration.blank = at == piece.size();
    const qsizetype nameStart = at;
    while (at < piece.size() && nameCharacter(piece[at]))
        ++at;
    const qsizetype nameEnd = at;
    at = skipTrivia(piece, at);
    if (nameStart == nameEnd || at == piece.size() || piece[at] != u':')
        return declaration;
    declaration.name = piece.sliced(nameStart, nameEnd - nameStart).toString().toLower();
    at = skipTrivia(piece, at + 1);
    declaration.valueStart = start + at;
    declaration.valueEnd = declaration.valueStart;

    enum class Token { Other, Bang, Important };
    Token previous = Token::Other;
    Token last = Token::Other;
    // Each comment, string and token is consumed once. The last significant token
    // also supplies the value boundary, so trailing trivia needs no backward search.
    while ((at = skipTrivia(piece, at)) < piece.size()) {
        Token token = Token::Other;
        const qsizetype tokenStart = at;
        if (const qsizetype after = skipQuoted(piece, at); after != at) {
            at = after;
        } else if (nameCharacter(piece[at])) {
            while (at < piece.size() && nameCharacter(piece[at]))
                ++at;
            if (piece.sliced(tokenStart, at - tokenStart).compare("important"_L1,
                                                                Qt::CaseInsensitive) == 0)
                token = Token::Important;
        } else if (piece[at] == u'\\') {
            at = std::min(at + 2, piece.size());
        } else {
            if (piece[at] == u'!')
                token = Token::Bang;
            ++at;
        }
        previous = last;
        last = token;
        declaration.valueEnd = start + at;
    }
    declaration.important = previous == Token::Bang && last == Token::Important;
    return declaration;
}

QList<Declaration> readDeclarations(QStringView text)
{
    QList<Declaration> declarations;
    qsizetype start = 0;
    int depth = 0;
    qsizetype at = 0;
    while (at < text.size()) {
        if (const qsizetype after = skipQuoted(text, at); after != at) {
            at = after;
            continue;
        }
        const QChar c = text[at];
        if (c == u'\\') {
            ++at;
        } else if (c == u'(' || c == u'[' || c == u'{') {
            ++depth;
        } else if (c == u')' || c == u']' || c == u'}') {
            depth = std::max(0, depth - 1);
        } else if (c == u';' && depth == 0) {
            declarations.append(readDeclaration(text, start, at));
            start = at + 1;
        }
        ++at;
    }
    if (start < text.size())
        declarations.append(readDeclaration(text, start, text.size()));
    return declarations;
}

// Whether a declaration with another name can change what property sets.
bool touches(const QString &other, const QString &property)
{
    if (other == "all"_L1)
        return true;
    if (property == "border-radius"_L1)
        return other.startsWith("border-"_L1) && other.endsWith("-radius"_L1);
    if (property == "width"_L1)
        return other == "inline-size"_L1;
    // padding-left for padding, and font for font-size.
    return other.startsWith(property + u'-') || property.startsWith(other + u'-');
}

// The declaration withStyle can replace; a later shorthand means it must append instead.
const Declaration *editableDeclaration(const QList<Declaration> &declarations,
                                       const QString &property)
{
    const Declaration *last = nullptr;
    for (const Declaration &declaration : declarations) {
        if (declaration.name == property)
            last = &declaration;
        else if (!declaration.name.isEmpty() && touches(declaration.name, property))
            last = nullptr;
    }
    return last;
}

} // namespace

QString withStyle(const QString &text, const QString &property, const QString &value)
{
    QString result = withCommentClosed(text);
    const QList<Declaration> declarations = readDeclarations(result);
    const Declaration *last = editableDeclaration(declarations, property);
    bool important = false;
    for (const Declaration &declaration : declarations) {
        if (declaration.name != property
            && (declaration.name.isEmpty() || !touches(declaration.name, property))) {
            continue;
        }
        important |= declaration.important;
    }

    const QString written = important ? value + " !important"_L1 : value;
    if (last) {
        return result.replace(last->valueStart, last->valueEnd - last->valueStart, written);
    }

    while (!result.isEmpty() && result.back().isSpace())
        result.chop(1);
    if (!result.isEmpty()) {
        if (!result.endsWith(u';') && !declarations.last().blank)
            result += u';';
        result += u' ';
    }
    return result + property + ": "_L1 + written + u';';
}

QString withStyleFrom(const QString &original, const QString &text, const QString &property)
{
    const auto lastOf = [&property](const QList<Declaration> &declarations) {
        const auto it = std::find_if(declarations.crbegin(), declarations.crend(),
                                     [&](const Declaration &d) { return d.name == property; });
        return it == declarations.crend() ? Declaration() : *it;
    };
    const Declaration ours = lastOf(readDeclarations(text));
    if (ours.name.isEmpty())
        return text;

    QString result = text;
    const auto originals = readDeclarations(original);
    const Declaration *before = editableDeclaration(originals, property);
    if (before) {
        return result.replace(ours.valueStart, ours.valueEnd - ours.valueStart,
                              original.mid(before->valueStart, before->valueEnd - before->valueStart));
    }
    result.remove(ours.start, ours.end + 1 - ours.start);
    return result.trimmed();
}

} // namespace wakaba
