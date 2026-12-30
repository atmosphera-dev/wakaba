// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "domtree.h"
#include "sourcelines.h"

#include <QAbstractListModel>
#include <QList>

#include <utility>

namespace wakaba {

// The page's source as tidy lines, one row each, kept current with the tree.
//
// Changes announce only the rows they affect. The model is reset only when the page is replaced.
class SourceModel : public QAbstractListModel
{
    Q_OBJECT
    // Whether somebody types into a piece of it. The page can end that by replacing the element.
    Q_PROPERTY(bool editing READ isEditing NOTIFY editingChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY canUndoChanged)

public:
    enum Role {
        // The element to mark on the page for this row.
        NodeIdRole = Qt::UserRole + 1,
        IndentRole,
        // A list of {kind, text}, where kind is "tag", "attribute", "text" or "fold". What
        // can be edited also has {node, attribute, start, wrong}; see SourceSpan.
        SpansRole,
        // 0 when there is no fold on this row.
        FoldIdRole,
        FoldedRole,
        ChangedRole,
        // Something to say below the line, or an empty text.
        RemarkRole,
        // Whether the remark is about words that the page has replaced; see putBack().
        ReplacedRole,
    };
    Q_ENUM(Role)

    // The tree must outlive the model.
    explicit SourceModel(DomTree *tree, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void toggleFold(int foldId);

    // The rows of a node with everything in it. A node behind a closed fold gives the fold's
    // rows. -1 when the node isn't in the page or has nothing to show.
    Q_INVOKABLE int firstRow(int nodeId) const;
    Q_INVOKABLE int lastRow(int nodeId) const;

    // Opens the closed folds that hide the lines of this node.
    void openAround(int nodeId);

    // Marks an element as changed by the kid, or no longer changed.
    Q_INVOKABLE void setChanged(int nodeId, bool changed);

    // Somebody starts to type into the piece with this place and start; see SpansRole. Returns
    // its text: the real one, only that white space which doesn't count is one space, as it is
    // shown. Undefined when there is no such piece.
    Q_INVOKABLE QVariant startEdit(int nodeId, const QString &attribute, int start);
    // The whole text of the piece after each key.
    Q_INVOKABLE void edit(const QString &text);
    // Done with it.
    Q_INVOKABLE void endEdit();
    // The same, and the piece gets back what it had at the start.
    Q_INVOKABLE void cancelEdit();
    bool isEditing() const { return m_editing; }

    // Takes the last change back.
    Q_INVOKABLE void undo();
    // Puts back what was typed, where the page has replaced it.
    Q_INVOKABLE void putBack(int row);
    bool canUndo() const { return m_canUndo; }
    void setCanUndo(bool can);

    // There is something to say about a place, or not any more.
    void setRemark(const SourcePlace &place, const std::optional<SourceRemark> &remark);
    // The page has everything that was typed, or never will. Until then it is still shown.
    void forgetDraft();

signals:
    void editingChanged();
    void canUndoChanged();
    // The page should have this as the whole value of the place.
    void edited(const wakaba::SourcePlace &place, const QString &value);
    // forgetDraft() has to follow.
    void editEnded();
    void undoWanted();
    void putBackWanted(const wakaba::SourcePlace &place);
    // The kid opened or closed the code of this element, for example of a picture.
    void contentsShown(int elementId, bool shown);

public:
    const QList<SourceRow> &rows() const { return m_rows; }
    const SourceState &state() const { return m_state; }

private:
    void reset();
    void forget(const QList<int> &nodeIds);
    void updateChild(int parentId, int childId);
    void updateTag(int nodeId);
    void updateWhole(int nodeId);
    void updateRange(int parentId, int childId);
    void updatePlace(const SourcePlace &place);
    void stopEditing();
    void replaceRows(int begin, int end, const QList<SourceRow> &rows);
    void removeMissing(int begin, const QList<int> &matches, int oldCount);
    void insertNew(int begin, const QList<SourceRow> &rows, const QList<int> &matches);
    void updateKept(int begin, const QList<SourceRow> &rows, const QList<int> &matches);

    int find(int nodeId, int from = 0) const;
    int findPart(int nodeId, SourceRow::Part part, int from = 0) const;
    int startOfContents(int nodeId) const;
    int startOf(int nodeId) const;
    int startAfter(int parentId, int childId) const;
    int contentIndent(int nodeId) const;
    int shownInsteadOf(int nodeId) const;
    int wrapperHead(int nodeId) const;
    std::pair<int, int> rangeOf(int nodeId) const;
    int lastRowOf(int nodeId, int first) const;

    DomTree *m_tree;
    SourceState m_state;
    bool m_editing = false;
    bool m_canUndo = false;
    // The piece as the page had it when the editing began.
    QString m_editedPiece;
    // Whether white space in it is part of the page.
    bool m_spaceCounts = false;
    SourceWriter m_writer;
    QList<SourceRow> m_rows;
};

} // namespace wakaba
