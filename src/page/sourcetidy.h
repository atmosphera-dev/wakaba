// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "domtree.h"

#include <QString>
#include <QStringList>

#include <utility>

// The decisions that make a page's source readable. Each is one pure function. None of them
// changes what the page says: whatever isn't shown at first is behind a fold.

namespace wakaba {

// Whether everything in this node is behind a fold until the kid opens it.
bool foldsAtFirst(const DomNode &node);

// Whether this is a <div> or <span> that holds one element and nothing else.
bool isWrapper(const DomTree &tree, const DomNode &node);

// Whether an attribute is shown right away. The others are behind a small fold in the tag.
bool isShownAttribute(const DomNode &node, const QString &name);

// How much of an attribute's value is shown right away: all of it, or the beginning of one
// that would bury everything around it. The rest is behind the same fold.
qsizetype shownLength(const DomNode &node, const DomAttribute &attribute);

// Whether line breaks and spaces in this element are part of the page.
bool keepsWhiteSpace(const DomNode &node);

// Whether text directly in this element is written as it is, without escapes.
bool holdsRawText(const DomNode &node);

// Whether somebody can change this text: not in programs and style rules.
bool isEditableText(const DomTree &tree, const DomNode &node);

// The same for an attribute. Styles have their own place, and programs aren't edited.
bool isEditableAttribute(const QString &name);

// Whether an attribute holds one address, which can be a wrong one.
bool isAddressAttribute(const QString &name);
// Whether this is only the beginning of a web address, for example "https://".
bool isBareScheme(const QString &address);

// Whether this element never has a closing tag.
bool isVoid(const DomNode &node);

bool isWhiteSpace(const QString &text);
// Where the words in a text start and how long they are, without the white space around them.
std::pair<qsizetype, qsizetype> wordsIn(const QString &text);
// The text after somebody changed what withSingleSpaces() shows of it to this. Everything they
// didn't touch stays exactly as it was, with all its white space.
QString withTyped(const QString &text, const QString &typed);
// What somebody is typing, letter by letter. No space of it gets lost at the end of a line.
QString asTyped(const QString &text);
// Turns every run of white space into one space. Never drops one: "a <b>" isn't "a<b>".
QString withSingleSpaces(const QString &text);
QString escapedText(const QString &text);
QString escapedAttribute(const QString &value);

// What a closed fold says it holds, for example "<svg> picture code".
QString foldLabel(const DomNode &node);
// The same for wrappers, given by name from the outside in.
QString wrapperLabel(const QStringList &names);

} // namespace wakaba
