// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QAbstractListModel>
#include <QColor>
#include <QHash>
#include <QList>
#include <QtQmlIntegration/qqmlintegration.h>

namespace wakaba {

// Styles of one element of a fake page, with the roles and methods of the real
// model. Changes are kept for each element until the page changes.
class FakeStyleModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString page READ page WRITE setPage NOTIFY pageChanged)
    Q_PROPERTY(int nodeId READ nodeId WRITE setNodeId NOTIFY nodeIdChanged)
    Q_PROPERTY(QString label READ label NOTIFY labelChanged)
    Q_PROPERTY(bool editing READ isEditing NOTIFY editingChanged)
    Q_PROPERTY(bool hasLine MEMBER m_hasLine NOTIFY lineChanged)
    Q_PROPERTY(bool typesLine READ typesLine NOTIFY editingChanged)
    Q_PROPERTY(QString lineText MEMBER m_lineText NOTIFY lineChanged)
    Q_PROPERTY(QString lineProblem MEMBER m_lineProblem NOTIFY lineChanged)

public:
    enum Role {
        PropertyRole = Qt::UserRole + 1,
        ValueRole,
        KindRole,
        NumberRole,
        UnitRole,
        ColorRole,
        PreviousRole,
        PiecesRole,
        EditedRole,
        ProblemRole,
        ChangedRole,
    };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString page() const { return m_page; }
    void setPage(const QString &page);
    int nodeId() const { return m_nodeId; }
    void setNodeId(int nodeId);
    QString label() const { return m_label; }

    Q_INVOKABLE void choose() { emit chosen(); }
    Q_INVOKABLE void setNumber(int row, double value);
    Q_INVOKABLE void setPieceNumber(int row, int, double value) { setNumber(row, value); }
    Q_INVOKABLE void setColor(int row, const QColor &color);
    Q_INVOKABLE void undo(int row);

    // Here a size is a number, a color is what QColor knows, and a line has a colon.
    Q_INVOKABLE QVariant startEdit(int row, int piece);
    Q_INVOKABLE QString startLine();
    Q_INVOKABLE void edit(const QString &text);
    Q_INVOKABLE void endEdit();
    Q_INVOKABLE void cancelEdit();
    Q_INVOKABLE void undoLine();
    bool isEditing() const { return m_edited != NoRow; }
    bool typesLine() const { return m_edited == LineRow; }

signals:
    void chosen();
    void pageChanged();
    void nodeIdChanged();
    void labelChanged();
    void editingChanged();
    void lineChanged();
    // What the element's style attribute says now.
    void inlineStyleChanged(int nodeId, const QString &style);

private:
    enum Row {
        FontSize,
        Color,
        RowCount,
        NoRow = -1,
        LineRow = -2,
    };
    struct Style
    {
        double fontSize = 0;
        QColor color;

        bool operator==(const Style &) const = default;
    };

    Style style() const { return m_changes.value(m_nodeId, m_original); }
    void change(const Style &style, int row);
    void load();
    QString shownText(int row) const;
    void leave();

    QString m_page;
    int m_nodeId = 0;
    QString m_label;
    Style m_original;
    QHash<int, Style> m_changes;

    int m_edited = NoRow;
    // What is typed, and what of it is wrong, in the row that was typed into last.
    int m_draftRow = NoRow;
    QString m_draft;
    QString m_problem;
    Style m_before;
    bool m_hasLine = false;
    QString m_lineText;
    QString m_lineProblem;
};

} // namespace wakaba
