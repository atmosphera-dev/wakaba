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

public:
    enum Role {
        // The element to mark on the page for this row.
        NodeIdRole = Qt::UserRole + 1,
        IndentRole,
        // A list of {kind, text}, where kind is "tag", "attribute", "text" or "fold". What
        // can be edited also has {node, attribute, start}; see SourceSpan.
        SpansRole,
        // 0 when there is no fold on this row.
        FoldIdRole,
        FoldedRole,
        ChangedRole,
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

signals:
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
    SourceWriter m_writer;
    QList<SourceRow> m_rows;
};

} // namespace wakaba
