// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sourcemodel.h"

#include "sourcetidy.h"

#include <QVariantMap>

#include <algorithm>
#include <utility>

namespace wakaba {

using namespace Qt::StringLiterals;

namespace {

QString nameOf(SourceSpan::Kind kind)
{
    switch (kind) {
    case SourceSpan::Tag:
        return u"tag"_s;
    case SourceSpan::Attribute:
        return u"attribute"_s;
    case SourceSpan::Text:
        return u"text"_s;
    case SourceSpan::Fold:
        return u"fold"_s;
    }
    return {};
}

QVariantList variantsOf(const QList<SourceSpan> &spans)
{
    QVariantList list;
    list.reserve(spans.size());
    for (const SourceSpan &span : spans) {
        QVariantMap map{{u"kind"_s, nameOf(span.kind)}, {u"text"_s, span.text}};
        if (span.place.node != 0) {
            map.insert(u"node"_s, span.place.node);
            map.insert(u"attribute"_s, span.place.attribute);
            map.insert(u"start"_s, span.start);
            map.insert(u"wrong"_s, span.wrong);
        }
        list.append(map);
    }
    return list;
}

QList<int> changedRoles(const SourceRow &before, const SourceRow &after)
{
    QList<int> roles;
    if (before.element != after.element)
        roles.append(SourceModel::NodeIdRole);
    if (before.indent != after.indent)
        roles.append(SourceModel::IndentRole);
    if (before.spans != after.spans)
        roles.append(SourceModel::SpansRole);
    if (before.foldId != after.foldId)
        roles.append(SourceModel::FoldIdRole);
    if (before.folded != after.folded)
        roles.append(SourceModel::FoldedRole);
    if (before.changed != after.changed)
        roles.append(SourceModel::ChangedRole);
    if (before.remark != after.remark)
        roles.append(SourceModel::RemarkRole);
    if (before.replaced != after.replaced)
        roles.append(SourceModel::ReplacedRole);
    return roles;
}

// For each new row the place of the same row among the old ones, or -1. The places only grow,
// so every row that is kept stays in its order.
QList<int> matchRows(const QList<SourceRow> &before, const QList<SourceRow> &after)
{
    const auto keyOf = [](const SourceRow &row) {
        return quint64(row.node) << 32 | quint64(row.line) << 3 | quint64(row.part);
    };

    QList<int> matches(after.size(), -1);
    // Most changes are small: skip what is the same at both ends.
    const int shorter = int(std::min(before.size(), after.size()));
    int head = 0;
    while (head < shorter && before.at(head).isSameRowAs(after.at(head))) {
        matches[head] = head;
        ++head;
    }
    const int shift = int(before.size() - after.size());
    int tail = int(after.size());
    while (tail > head && tail + shift > head
           && before.at(tail + shift - 1).isSameRowAs(after.at(tail - 1))) {
        --tail;
        matches[tail] = tail + shift;
    }

    QHash<quint64, int> places;
    for (int i = head; i < tail + shift; ++i)
        places.insert(keyOf(before.at(i)), i);
    int last = head - 1;
    for (int i = head; i < tail; ++i) {
        const int place = places.value(keyOf(after.at(i)), -1);
        if (place > last)
            matches[i] = last = place;
    }
    return matches;
}

} // namespace

SourceModel::SourceModel(DomTree *tree, QObject *parent)
    : QAbstractListModel(parent), m_tree(tree), m_writer(*tree, m_state), m_rows(m_writer.all())
{
    connect(tree, &DomTree::documentReset, this, &SourceModel::reset);
    connect(tree, &DomTree::nodesRemoved, this, &SourceModel::forget);
    connect(tree, &DomTree::childChanged, this, &SourceModel::updateChild);
    connect(tree, &DomTree::childrenReplaced, this, &SourceModel::updateWhole);
    connect(tree, &DomTree::attributesChanged, this, &SourceModel::updateTag);
}

int SourceModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant SourceModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
        return {};

    const SourceRow &row = m_rows.at(index.row());
    switch (role) {
    case NodeIdRole:
        return row.element;
    case IndentRole:
        return row.indent;
    case SpansRole:
        return variantsOf(row.spans);
    case FoldIdRole:
        return row.foldId;
    case FoldedRole:
        return row.folded;
    case ChangedRole:
        return row.changed;
    case RemarkRole:
        return row.remark;
    case ReplacedRole:
        return row.replaced.has_value();
    }
    return {};
}

QHash<int, QByteArray> SourceModel::roleNames() const
{
    return {
            {NodeIdRole, "nodeId"}, {IndentRole, "indent"},     {SpansRole, "spans"},
            {FoldIdRole, "foldId"}, {FoldedRole, "folded"},     {ChangedRole, "changed"},
            {RemarkRole, "remark"}, {ReplacedRole, "replaced"},
    };
}

void SourceModel::toggleFold(int foldId)
{
    const int id = nodeOfFold(foldId);
    const DomNode *node = m_tree->node(id);
    if (foldId <= 0 || !node)
        return;

    const bool open = !m_state.open.contains(foldId);
    const auto set = [this, open](int fold) {
        if (open)
            m_state.open.insert(fold);
        else
            m_state.open.remove(fold);
    };
    switch (kindOfFold(foldId)) {
    case FoldKind::Contents:
        if (foldsAtFirst(*node)) {
            set(foldId);
            updateWhole(id);
            emit contentsShown(node->link == DomNode::FrameDocument ? node->parent : id, open);
        }
        break;
    case FoldKind::Attributes:
        if (node->type == DomNode::Element) {
            set(foldId);
            updateTag(id);
        }
        break;
    case FoldKind::Wrapper: {
        // Wrappers that share a fold open and close together.
        const QList<int> run = m_writer.wrapperRun(id);
        for (const int wrapper : run)
            set(foldIdOf(wrapper, FoldKind::Wrapper));
        if (!run.isEmpty())
            updateWhole(id);
        break;
    }
    case FoldKind::Missing:
        m_tree->requestChildren(id);
        break;
    }
}

int SourceModel::firstRow(int nodeId) const
{
    return rangeOf(nodeId).first;
}

int SourceModel::lastRow(int nodeId) const
{
    return rangeOf(nodeId).second;
}

void SourceModel::openAround(int nodeId)
{
    // From the outside in: what is in a closed fold shows its own folds only afterwards.
    QList<int> around;
    for (int id = m_tree->parentOf(nodeId); id != 0; id = m_tree->parentOf(id))
        around.prepend(id);
    for (const int id : std::as_const(around)) {
        if (foldsAtFirst(*m_tree->node(id)) && !m_writer.isOpen(id, FoldKind::Contents))
            toggleFold(foldIdOf(id, FoldKind::Contents));
    }
    if (m_tree->node(nodeId) && m_writer.isWrapper(nodeId)
        && !m_writer.isOpen(nodeId, FoldKind::Wrapper))
        toggleFold(foldIdOf(nodeId, FoldKind::Wrapper));
}

void SourceModel::setChanged(int nodeId, bool changed)
{
    const DomNode *node = m_tree->node(nodeId);
    if (!node || node->type != DomNode::Element || changed == m_state.changed.contains(nodeId))
        return;
    if (changed)
        m_state.changed.insert(nodeId);
    else
        m_state.changed.remove(nodeId);
    // A changed wrapper leaves its fold, so more than its own row can change.
    if (isWrapper(*m_tree, *node))
        updateWhole(nodeId);
    else
        updateTag(nodeId);
}

QVariant SourceModel::startEdit(int nodeId, const QString &attribute, int start)
{
    const SourcePlace place{nodeId, attribute};
    if (m_editing)
        endEdit();
    forgetDraft();
    const DomNode *node = m_tree->node(nodeId);
    if (!node)
        return {};
    QString value = node->value;
    if (!attribute.isEmpty()) {
        const auto found = std::ranges::find(node->attributes, attribute, &DomAttribute::name);
        if (found == node->attributes.cend())
            return {};
        value = found->value;
    }
    // Somebody goes on with what the page didn't take.
    const auto remark = std::ranges::find(m_state.remarks, place, &SourceRemark::place);
    if (remark != m_state.remarks.cend() && remark->kind != SourceRemark::Replaced)
        value = remark->text;
    const int parent = attribute.isEmpty() ? node->parent : nodeId;
    for (int row = firstRow(parent); row >= 0 && row <= lastRow(parent); ++row) {
        const auto &spans = m_rows.at(row).spans;
        const auto span = std::ranges::find_if(spans, [&](const SourceSpan &span) {
            return span.place == place && span.start == start;
        });
        if (span == spans.cend())
            continue;
        m_editedPiece = value.sliced(span->start, span->length);
        m_spaceCounts = !attribute.isEmpty() || m_writer.whiteSpaceRoot(node->parent) != 0;
        m_state.draft = {.place = place,
                         .before = value.first(span->start),
                         .after = value.sliced(span->start + span->length),
                         .text = m_spaceCounts ? m_editedPiece : withSingleSpaces(m_editedPiece)};
        m_editing = true;
        updatePlace(place);
        emit editingChanged();
        return m_state.draft->text;
    }
    return {};
}

void SourceModel::edit(const QString &text)
{
    if (!m_editing || m_state.draft->text == text)
        return;
    SourceDraft &draft = *m_state.draft;
    draft.text = text;
    const SourcePlace place = draft.place;
    const QString piece = m_spaceCounts ? text : withTyped(m_editedPiece, text);
    const QString value = draft.before + piece + draft.after;
    updatePlace(place);
    emit edited(place, value);
}

void SourceModel::endEdit()
{
    if (!std::exchange(m_editing, false))
        return;
    emit editingChanged();
    emit editEnded();
}

void SourceModel::setRemark(const SourcePlace &place, const std::optional<SourceRemark> &remark)
{
    const auto known = std::ranges::find(m_state.remarks, place, &SourceRemark::place);
    if (known == m_state.remarks.end() ? !remark : remark == *known)
        return;
    if (known != m_state.remarks.end())
        m_state.remarks.erase(known);
    if (remark)
        m_state.remarks.append(*remark);
    updatePlace(place);
}

void SourceModel::cancelEdit()
{
    if (!m_editing)
        return;
    edit(m_spaceCounts ? m_editedPiece : withSingleSpaces(m_editedPiece));
    endEdit();
}

void SourceModel::forgetDraft()
{
    if (m_editing || !m_state.draft)
        return;
    const SourcePlace place = m_state.draft->place;
    m_state.draft.reset();
    updatePlace(place);
}

// What was typed into is gone.
void SourceModel::stopEditing()
{
    m_state.draft.reset();
    if (!std::exchange(m_editing, false))
        return;
    emit editingChanged();
    emit editEnded();
}

void SourceModel::undo()
{
    endEdit();
    emit undoWanted();
}

void SourceModel::putBack(int row)
{
    if (row < 0 || row >= m_rows.size() || !m_rows.at(row).replaced)
        return;
    const SourcePlace place = *m_rows.at(row).replaced;
    endEdit();
    emit putBackWanted(place);
}

void SourceModel::setCanUndo(bool can)
{
    if (std::exchange(m_canUndo, can) != can)
        emit canUndoChanged();
}

void SourceModel::reset()
{
    beginResetModel();
    m_state = {};
    m_rows = m_writer.all();
    endResetModel();
    stopEditing();
}

void SourceModel::forget(const QList<int> &nodeIds)
{
    if (m_state.draft && nodeIds.contains(m_state.draft->place.node))
        stopEditing();
    m_state.remarks.removeIf(
            [&](const SourceRemark &remark) { return nodeIds.contains(remark.place.node); });
    for (const int id : nodeIds) {
        m_state.changed.remove(id);
        for (const FoldKind kind : {FoldKind::Contents, FoldKind::Attributes, FoldKind::Wrapper})
            m_state.open.remove(foldIdOf(id, kind));
    }
}

// A child was added, removed, or its text changed.
void SourceModel::updateChild(int parentId, int childId)
{
    const DomNode *parent = m_tree->node(parentId);
    if (!parent)
        return;
    const bool ownRows = m_writer.isTransparent(parentId)
            ? parent->type != DomNode::Document && m_writer.showsContents(parentId)
            : m_writer.whiteSpaceRoot(parentId) == 0 && !m_writer.isWrapper(parentId)
                    && m_writer.closesSeparately(parentId)
                    && findPart(parentId, SourceRow::Opening) >= 0
                    && findPart(parentId, SourceRow::Closing) >= 0
                    && !m_writer.isOpen(parentId, FoldKind::Wrapper);
    // Usually the parent looks the same as before, and only the child's rows change. Otherwise
    // the parent changed its form, for example from one line to several.
    if (ownRows)
        updateRange(parentId, childId);
    else
        updateWhole(parentId);
}

void SourceModel::updatePlace(const SourcePlace &place)
{
    if (!place.attribute.isEmpty())
        updateTag(place.node);
    else if (const int parent = m_tree->parentOf(place.node); m_writer.showsContents(parent))
        updateChild(parent, place.node);
}

void SourceModel::updateTag(int nodeId)
{
    if (const int root = m_writer.whiteSpaceRoot(nodeId)) {
        updateWhole(root);
        return;
    }
    const int row = findPart(nodeId, SourceRow::Opening);
    if (row >= 0)
        updateKept(row, {m_writer.openingRow(nodeId, m_rows.at(row).indent)}, {0});
}

// Brings the rows of a node with everything in it up to date, and of whatever around it
// depends on them.
void SourceModel::updateWhole(int nodeId)
{
    if (!m_tree->node(nodeId) || m_writer.isHidden(nodeId))
        return;
    int id = nodeId;
    if (const int root = m_writer.whiteSpaceRoot(id))
        id = root;
    while (m_writer.isTransparent(id) && !foldsAtFirst(*m_tree->node(id))
           && m_tree->parentOf(id) != 0) {
        id = m_tree->parentOf(id);
    }
    while (m_writer.isWrapper(m_tree->parentOf(id)))
        id = m_tree->parentOf(id);

    const int parent = m_tree->parentOf(id);
    if (parent == 0)
        replaceRows(0, int(m_rows.size()), m_writer.all());
    else if (m_writer.showsContents(parent))
        updateRange(parent, id);
}

// Brings one child's rows up to date. The parent's own rows must be right already.
void SourceModel::updateRange(int parentId, int childId)
{
    const int first = find(childId, startOfContents(parentId));
    if (!m_tree->node(childId)) {
        // The rows of a removed child are those whose nodes are gone.
        int end = first;
        while (end >= 0 && end < m_rows.size() && !m_tree->node(m_rows.at(end).node))
            ++end;
        if (first >= 0)
            replaceRows(first, end, {});
        return;
    }
    const int end = startAfter(parentId, childId);
    replaceRows(first < 0 ? end : first, end, m_writer.rowsOf(childId, contentIndent(parentId)));
}

void SourceModel::replaceRows(int begin, int end, const QList<SourceRow> &rows)
{
    const QList<int> matches = matchRows(m_rows.mid(begin, end - begin), rows);
    removeMissing(begin, matches, end - begin);
    insertNew(begin, rows, matches);
    updateKept(begin, rows, matches);
}

// Removes the old rows that no new row matches, from the bottom up.
void SourceModel::removeMissing(int begin, const QList<int> &matches, int oldCount)
{
    int next = oldCount;
    const auto removeBetween = [this, begin](int from, int to) {
        if (from >= to)
            return;
        beginRemoveRows({}, begin + from, begin + to - 1);
        m_rows.remove(begin + from, to - from);
        endRemoveRows();
    };
    for (auto match = matches.crbegin(); match != matches.crend(); ++match) {
        if (*match < 0)
            continue;
        removeBetween(*match + 1, next);
        next = *match;
    }
    removeBetween(0, next);
}

void SourceModel::insertNew(int begin, const QList<SourceRow> &rows, const QList<int> &matches)
{
    for (int i = 0; i < rows.size();) {
        int end = i;
        while (end < rows.size() && matches.at(end) < 0)
            ++end;
        if (end > i) {
            beginInsertRows({}, begin + i, begin + end - 1);
            m_rows.insert(begin + i, end - i, SourceRow());
            std::copy(rows.cbegin() + i, rows.cbegin() + end, m_rows.begin() + begin + i);
            endInsertRows();
        }
        i = end + 1;
    }
}

// Updates the rows that were there before, and announces neighbors with the same change together.
void SourceModel::updateKept(int begin, const QList<SourceRow> &rows, const QList<int> &matches)
{
    int runStart = 0;
    QList<int> runRoles;
    const auto announce = [&](int runEnd) {
        if (!runRoles.isEmpty())
            emit dataChanged(index(begin + runStart), index(begin + runEnd - 1), runRoles);
    };
    for (int i = 0; i < rows.size(); ++i) {
        QList<int> roles;
        if (matches.at(i) >= 0) {
            roles = changedRoles(m_rows.at(begin + i), rows.at(i));
            m_rows[begin + i] = rows.at(i);
        }
        if (roles != runRoles) {
            announce(i);
            runStart = i;
            runRoles = roles;
        }
    }
    announce(int(rows.size()));
}

int SourceModel::find(int nodeId, int from) const
{
    for (int row = std::max(from, 0); row < m_rows.size(); ++row) {
        if (m_rows.at(row).node == nodeId)
            return row;
    }
    return -1;
}

int SourceModel::findPart(int nodeId, SourceRow::Part part, int from) const
{
    for (int row = std::max(from, 0); row < m_rows.size(); ++row) {
        if (m_rows.at(row).node == nodeId && m_rows.at(row).part == part)
            return row;
    }
    return -1;
}

// A row at or before the first of the node's contents.
int SourceModel::startOfContents(int nodeId) const
{
    int id = nodeId;
    while (m_writer.isTransparent(id) && m_tree->parentOf(id) != 0)
        id = m_tree->parentOf(id);
    return std::max(find(id), 0);
}

// The first row of a node whose parent's contents are shown, or -1 when it has none.
int SourceModel::startOf(int nodeId) const
{
    if (m_writer.isHidden(nodeId))
        return -1;
    if (!m_writer.isTransparent(nodeId) || foldsAtFirst(*m_tree->node(nodeId)))
        return find(nodeId);
    for (const int child : m_writer.contentsOf(nodeId)) {
        const int row = startOf(child);
        if (row >= 0)
            return row;
    }
    return -1;
}

// The row after the last of a child: the next sibling's first, or the parent's closing tag.
// With a child of 0, the row after all of the parent's contents.
int SourceModel::startAfter(int parentId, int childId) const
{
    int parent = parentId;
    int child = childId;
    while (true) {
        if (child != 0) {
            const QList<int> siblings = m_writer.contentsOf(parent);
            for (qsizetype i = siblings.indexOf(child) + 1; i < siblings.size(); ++i) {
                const int row = startOf(siblings.at(i));
                if (row >= 0)
                    return row;
            }
        }
        if (!m_writer.isTransparent(parent))
            return findPart(parent, SourceRow::Closing);
        if (m_tree->parentOf(parent) == 0)
            return int(m_rows.size());
        child = parent;
        parent = m_tree->parentOf(parent);
    }
}

int SourceModel::contentIndent(int nodeId) const
{
    int id = nodeId;
    while (m_writer.isTransparent(id)) {
        if (foldsAtFirst(*m_tree->node(id)))
            return m_rows.at(find(id)).indent;
        if (m_tree->parentOf(id) == 0)
            return 0;
        id = m_tree->parentOf(id);
    }
    return m_rows.at(findPart(id, SourceRow::Opening)).indent + 1;
}

// The node itself when it has rows, otherwise the closest one around it that stands for it.
int SourceModel::shownInsteadOf(int nodeId) const
{
    int shown = nodeId;
    for (int id = nodeId; id != 0; id = m_tree->parentOf(id)) {
        const bool closed =
                foldsAtFirst(*m_tree->node(id)) && !m_writer.isOpen(id, FoldKind::Contents);
        if (closed)
            shown = id;
        else if (m_writer.isHidden(id))
            shown = m_tree->parentOf(id);
    }
    return shown;
}

// The outermost of the wrappers that share a fold with this one.
int SourceModel::wrapperHead(int nodeId) const
{
    const bool open = m_writer.isOpen(nodeId, FoldKind::Wrapper);
    int head = nodeId;
    for (int id = m_tree->parentOf(head);
         m_writer.isWrapper(id) && m_writer.isOpen(id, FoldKind::Wrapper) == open;
         id = m_tree->parentOf(head)) {
        head = id;
    }
    return head;
}

std::pair<int, int> SourceModel::rangeOf(int nodeId) const
{
    constexpr std::pair<int, int> none(-1, -1);
    if (!m_tree->node(nodeId))
        return none;
    int id = shownInsteadOf(nodeId);

    if (const int root = m_writer.verbatimRoot(id); root != 0 && root != id) {
        const int top = findPart(root, SourceRow::Opening);
        const auto [first, last] = m_writer.verbatimLines(root, id);
        return {top + first, top + last};
    }
    if (m_writer.isTransparent(id) && !foldsAtFirst(*m_tree->node(id))) {
        const int first = startOf(id);
        return first < 0 ? none : std::pair(first, startAfter(id, 0) - 1);
    }
    if (m_writer.isWrapper(id) && !m_writer.isOpen(id, FoldKind::Wrapper))
        id = wrapperHead(id);
    int first = find(id);
    if (first < 0) {
        // Text that shares a line with its element.
        id = m_tree->parentOf(id);
        first = find(id);
    }
    return first < 0 ? none : std::pair(first, lastRowOf(id, first));
}

int SourceModel::lastRowOf(int nodeId, int first) const
{
    int id = nodeId;
    int row = first;
    // Closed wrappers end where the element in them ends.
    while (m_writer.isWrapper(id) && !m_writer.isOpen(id, FoldKind::Wrapper)) {
        id = m_writer.wrappedElement(m_writer.wrapperRun(id).last());
        row = find(id, row);
    }
    const bool closed = foldsAtFirst(*m_tree->node(id)) && !m_writer.isOpen(id, FoldKind::Contents);
    if (closed)
        return row;
    if (m_writer.isTransparent(id))
        return startAfter(id, 0) - 1;
    if (m_writer.closesSeparately(id))
        return findPart(id, SourceRow::Closing, row);
    while (row + 1 < m_rows.size() && m_rows.at(row + 1).node == id)
        ++row;
    return row;
}

} // namespace wakaba
