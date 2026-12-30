// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "domtree.h"

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

#include <optional>
#include <utility>

namespace wakaba {

// Something in the page that has a value: a text, or an attribute of an element.
struct SourcePlace
{
    // 0 for none.
    int node = 0;
    // Empty for the text of the node.
    QString attribute;

    bool operator==(const SourcePlace &) const = default;
};

struct SourceSpan
{
    enum Kind { Tag, Attribute, Text, Fold };

    Kind kind = Text;
    QString text = {};
    // What can be edited here, and which part of its real value this is. The text shows that
    // part tidied up: with escapes, single spaces, and perhaps only its beginning.
    SourcePlace place = {};
    qsizetype start = 0;
    qsizetype length = 0;
    // The page can't use what is written here, and still has what was there before.
    bool wrong = false;

    bool operator==(const SourceSpan &) const = default;
};

struct SourceRow
{
    enum Part {
        // "+ Show ..." or "- Hide ..."
        FoldLine,
        // The opening tag, with the whole element if it fits on this line.
        Opening,
        // Text, or the lines after the first of something that keeps its white space.
        Line,
        // Stands for children the browser has not sent yet.
        Waiting,
        Closing,
    };

    // These three say which row this is. No two rows have the same.
    int node = 0;
    Part part = Line;
    int line = 0;

    // The element to mark on the page for this row.
    int element = 0;
    int indent = 0;
    QList<SourceSpan> spans;
    int foldId = 0;
    bool folded = false;
    bool changed = false;
    // Something to say about a piece of this line, or nothing.
    QString remark = {};
    // The piece where the words that the page has replaced can be put back.
    std::optional<SourcePlace> replaced = {};

    bool isSameRowAs(const SourceRow &other) const
    {
        return node == other.node && part == other.part && line == other.line;
    }
    bool operator==(const SourceRow &) const = default;
};

enum class FoldKind { Contents, Attributes, Wrapper, Missing };

// A fold keeps its id as long as its node is in the tree.
constexpr int foldIdOf(int nodeId, FoldKind kind)
{
    return nodeId * 4 + int(kind);
}
constexpr int nodeOfFold(int foldId)
{
    return foldId / 4;
}
constexpr FoldKind kindOfFold(int foldId)
{
    return FoldKind(foldId % 4);
}

// What somebody types into a piece of the source. Until the page has it too, this is shown and
// not what the page has.
struct SourceDraft
{
    SourcePlace place;
    // The rest of the real value, which isn't edited.
    QString before = {};
    QString after = {};
    // Exactly as typed.
    QString text = {};
};

// What there is to say about a piece that somebody has changed.
struct SourceRemark
{
    enum Kind {
        // Of an address nothing is there but its beginning.
        NoSite,
        // An address that makes no sense.
        NoAddress,
        // The page has put something else there since.
        Replaced,
    };

    SourcePlace place;
    Kind kind = NoAddress;
    // What was written, which the page doesn't have.
    QString text;

    bool operator==(const SourceRemark &) const = default;
};

// What the kid did to the source, apart from the page itself.
struct SourceState
{
    std::optional<SourceDraft> draft = {};
    // At most one for each place.
    QList<SourceRemark> remarks = {};
    // Ids of the folds that are open.
    QSet<int> open = {};
    // Elements the kid changed. They are never hidden among folded wrappers.
    QSet<int> changed = {};
};

// Turns the tree into rows. Depends on nothing but the tree and the state.
class SourceWriter
{
public:
    SourceWriter(const DomTree &tree, const SourceState &state) : m_tree(tree), m_state(state) { }

    // The whole page: the head and the body, without the doctype and the <html> tag.
    QList<SourceRow> all() const;
    // One node with everything in it.
    QList<SourceRow> rowsOf(int nodeId, int indent) const;
    // Only the first row of an element, not counting its fold line.
    SourceRow openingRow(int nodeId, int indent) const;

    bool isOpen(int nodeId, FoldKind kind) const;
    // Whether the node is a wrapper that may be behind a fold.
    bool isWrapper(int nodeId) const;
    // This wrapper and those directly inside it that share one fold with it.
    QList<int> wrapperRun(int nodeId) const;
    // The one element in a wrapper.
    int wrappedElement(int nodeId) const;
    // Whether the node has no rows of its own, only those of what is in it.
    bool isTransparent(int nodeId) const;
    // Whether the node is never shown, such as spaces between two tags.
    bool isHidden(int nodeId) const;
    // Whether the closing tag has a row of its own.
    bool closesSeparately(int nodeId) const;
    // False when the node's contents are behind a closed fold.
    bool showsContents(int nodeId) const;
    // What is in the node, in the order it is written.
    QList<int> contentsOf(int nodeId) const;
    // The outermost element around the node, or the node, that keeps white space. 0 for none.
    int whiteSpaceRoot(int nodeId) const;
    // The element whose rows show this node exactly as written, line by line. 0 for none.
    int verbatimRoot(int nodeId) const;
    // The first and last line of a node in such an element, counted from the element's first.
    std::pair<int, int> verbatimLines(int rootId, int nodeId) const;

private:
    struct Verbatim;

    const DomNode &node(int nodeId) const { return *m_tree.node(nodeId); }
    bool isPlain(int nodeId) const;
    bool isVerbatim(const DomNode &node, bool keepsSpace) const;
    bool isOneLine(const DomNode &node) const;
    int elementOf(int nodeId) const;
    int addOpeningTag(QList<SourceSpan> &spans, const DomNode &node, int foldOwner) const;
    void addText(QList<SourceSpan> &spans, const DomNode &node) const;
    void addAttributeFold(SourceRow &row, int foldOwner) const;
    QString written(const DomNode &text, const QString &part) const;
    bool isEditable(const DomNode &text) const;
    const SourceDraft *draftOf(int nodeId, const QString &attribute = {}) const;
    const SourceRemark *remarkOn(int nodeId, const QString &attribute = {}) const;
    void addRemark(SourceRow &row) const;
    bool isEmptied(const DomNode &text) const;
    Verbatim writeVerbatim(int rootId, int wantedId) const;
    void writeLines(Verbatim &lines, const DomNode &text) const;

    SourceRow foldRow(const DomNode &node, int indent) const;
    SourceRow wrapperRow(const QList<int> &run, int indent) const;
    SourceRow waitingRow(const DomNode &node, int indent) const;
    SourceRow closingRow(const DomNode &node, int indent) const;
    QList<SourceRow> verbatimRows(const DomNode &node, int indent) const;
    QList<SourceRow> textRows(const DomNode &node, int indent, bool keepsSpace) const;
    QList<SourceRow> commentRows(const DomNode &node, int indent) const;

    const DomTree &m_tree;
    const SourceState &m_state;
};

} // namespace wakaba
