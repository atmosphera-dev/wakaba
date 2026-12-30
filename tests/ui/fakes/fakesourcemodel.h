// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QList>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

namespace wakaba {

// Source lines of a fake page, with the roles and methods of the real model.
class FakeSourceModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString page READ page WRITE setPage NOTIFY pageChanged)
    Q_PROPERTY(bool editing READ isEditing NOTIFY editingChanged)
    // In the real model this follows from the changes.
    Q_PROPERTY(bool canUndo MEMBER m_canUndo NOTIFY canUndoChanged)

public:
    enum Role {
        NodeIdRole = Qt::UserRole + 1,
        IndentRole,
        SpansRole,
        FoldIdRole,
        FoldedRole,
        ChangedRole,
        RemarkRole,
        ReplacedRole,
    };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString page() const { return m_page; }
    void setPage(const QString &page);

    Q_INVOKABLE void toggleFold(int foldId);
    Q_INVOKABLE int firstRow(int nodeId) const;
    Q_INVOKABLE int lastRow(int nodeId) const;

    // Texts, and attributes made with addLine(), can be typed into.
    Q_INVOKABLE QVariant startEdit(int nodeId, const QString &attribute, int start);
    Q_INVOKABLE void edit(const QString &text);
    Q_INVOKABLE void endEdit();
    Q_INVOKABLE void cancelEdit();
    Q_INVOKABLE void undo() { emit undoWanted(); }
    bool isEditing() const { return m_editedRow >= 0; }

    // Says something about a span of a row, which is wrong then; without a text it is fine.
    Q_INVOKABLE void setRemark(int row, int span, const QString &remark);
    // Says that the page has replaced something in a row, or not any more.
    Q_INVOKABLE void setReplaced(int row, bool replaced);
    Q_INVOKABLE void putBack(int row) { setReplaced(row, false); }
    // Shows an inline style on an element; an empty one takes it away.
    Q_INVOKABLE void setInlineStyle(int nodeId, const QString &style);
    // Adds lines of text under the header, for tests that need a long page.
    Q_INVOKABLE void addLines(int count);
    // Adds one line with these spans at the end.
    Q_INVOKABLE void addLine(int nodeId, int foldId, const QVariantList &spans);

signals:
    void pageChanged();
    void editingChanged();
    void canUndoChanged();
    void undoWanted();

private:
    struct Line
    {
        int nodeId = 0;
        int indent = 0;
        QVariantList spans;
        int foldId = 0;
        bool folded = false;
        bool changed = false;
        QString remark = {};
        bool replaced = false;
    };

    int rowOfFold(int foldId) const;
    void setEditedText(const QString &text);

    QString m_page;
    QList<Line> m_lines;
    bool m_canUndo = false;
    int m_editedRow = -1;
    int m_editedSpan = -1;
    QString m_textBefore;
};

} // namespace wakaba
