// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "styleeditor.h"
#include "stylerows.h"

#include <QAbstractListModel>
#include <QHash>
#include <QList>
#include <QSet>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QTimer>

#include <memory>
#include <optional>

namespace wakaba {

class EditSteps;
class PageInspector;

// The styles of the pointed element, one row per property. Changing a row changes the page.
//
// Changes last until the page goes away, also while another element is shown.
class StyleModel : public QAbstractListModel
{
    Q_OBJECT
    // The element's tag, for example "h1". Empty when nothing is shown.
    Q_PROPERTY(QString label READ label NOTIFY labelChanged)
    // Whether somebody types a value or a new line.
    Q_PROPERTY(bool editing READ isEditing NOTIFY editingChanged)
    // The line that is being added: what is typed there, and what is wrong with it, as in
    // ProblemRole.
    Q_PROPERTY(bool hasLine READ hasLine NOTIFY lineChanged)
    Q_PROPERTY(bool typesLine READ typesLine NOTIFY editingChanged)
    Q_PROPERTY(QString lineText READ lineText NOTIFY lineChanged)
    Q_PROPERTY(QString lineProblem READ lineProblem NOTIFY lineChanged)

public:
    enum Role {
        PropertyRole = Qt::UserRole + 1,
        // As shown: "48px", "#263653", "10px 20px".
        ValueRole,
        // "number", "color" or "text".
        KindRole,
        NumberRole,
        UnitRole,
        // In the form of a QML color: #RRGGBB, or #AARRGGBB when not opaque.
        ColorRole,
        // The value before the first change, empty when unchanged and for an added line.
        PreviousRole,
        // Whether the page keeps its own value although it took the change, for example
        // because a rule of it says !important.
        // Confirmed on a second computed read: a returned number alone is not this notice.
        InsistsRole,
        // The parts that can be typed, each {text, unit, number, isNumber, wrong}. Only a number
        // can also be dragged.
        PiecesRole,
        // The piece that somebody types into, or -1.
        EditedRole,
        // Why the page doesn't have what is typed: "color", "size" or "value" for something
        // that is none, "property" for a name that CSS doesn't have, "line" for a line that
        // is none. Empty when there is nothing to say.
        ProblemRole,
        ChangedRole,
    };
    Q_ENUM(Role)

    // Both must outlive the model.
    explicit StyleModel(PageInspector *inspector, EditSteps *steps, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString label() const { return m_label; }
    // Whether a style of this element is changed.
    bool isChanged(int nodeId) const { return m_editor.isChanged(nodeId); }

    // The user starts to work with the element that is shown here, even if the page is about
    // to show another one. Every change does this as well. What follows is a new step.
    Q_INVOKABLE void choose();

    // Cheap enough for every step of a drag. The row shows the new value at once and, when
    // the page has answered, the value the page really uses.
    // These do nothing for a row of another kind.
    Q_INVOKABLE void setNumber(int row, double value);
    // One of several numbers.
    Q_INVOKABLE void setPieceNumber(int row, int piece, double value);
    // Takes a QML color, or a text in the form of ColorRole.
    Q_INVOKABLE void setColor(int row, const QString &color);
    Q_INVOKABLE void undo(int row);

    // Somebody types a piece of a value. Returns what is there, or nothing when it can't be
    // typed. The page gets each value that makes sense; what makes none stays in the row with
    // its problem, and the page keeps the last one that did.
    Q_INVOKABLE QVariant startEdit(int row, int piece);
    // Types a new line, or goes on with one that was wrong.
    Q_INVOKABLE QString startLine();
    Q_INVOKABLE void edit(const QString &text);
    Q_INVOKABLE void endEdit();
    // Back to how it was before the typing began.
    Q_INVOKABLE void cancelEdit();
    Q_INVOKABLE void undoLine();
    bool isEditing() const { return m_edited.has_value(); }
    bool hasLine() const { return m_line.has_value(); }
    bool typesLine() const { return m_edited && m_edited->isEmpty(); }
    QString lineText() const { return m_line ? m_line->text : QString(); }
    QString lineProblem() const { return m_line ? m_line->problem : QString(); }

signals:
    void labelChanged();
    void editingChanged();
    void lineChanged();
    // See choose().
    void chosen(int nodeId);
    // An element got its first change, or its last one was undone. After the document was
    // read again, the changed elements are told again with their new node ids.
    void elementChanged(int nodeId, bool changed);

private:
    // What has to be known about an element before it can be shown.
    struct Reading;

    // A value while it is typed, and afterwards while it makes no sense.
    struct Draft
    {
        QList<StylePiece> pieces;
        int piece = 0;
        QString problem = {};
        // The page hasn't said yet whether it makes sense.
        bool asked = false;
        // The change that the property had before.
        std::optional<StyleChange> before = {};
    };
    // What a new line has changed.
    struct LineChange
    {
        QString property;
        std::optional<StyleChange> before;
    };
    struct Line
    {
        QString text = {};
        QString problem = {};
        bool asked = false;
        // Shared with the step that takes it back.
        std::shared_ptr<LineChange> change = std::make_shared<LineChange>();
    };

    bool isRow(int row) const { return row >= 0 && row < m_rows.size(); }
    std::optional<StyleChange> changeOf(const QString &property) const;
    std::optional<StyleValue> previousOf(const QString &property) const;
    int rowOf(const QString &property) const;
    QVariantList pieces(const StyleRow &row) const;
    QList<StyleRow> rowsOf(const QHash<QString, QString> &computed) const;
    void select();
    void chooseShown();
    void show(const Reading &reading);
    void showNothing();
    void changeTo(int row, const StyleValue &value);
    void writeTo(int row, const StyleValue &value);
    void editPiece(const QString &text);
    void editLine(const QString &text);
    void onPieceChecked(const QString &property, const QString &value, bool fits);
    void onLineChecked(const QString &text, bool isKnown, bool fits);
    void changeByLine(const StyleLine &line);
    void takeBackLine(const LineChange &change);
    void tellDraft(const QString &property);
    void forgetDraft(const QString &property);
    void forgetTyping();
    void noteStep(const QString &property, const QString &after);
    void restore(int element, const QString &property, const std::optional<StyleChange> &change);
    void showWish(int row, const StyleValue &value);
    void setValue(int row, const StyleValue &value);
    void onSettled(int element);
    void onDomEvent(const QString &method, const QJsonObject &params);
    void onBoxChanged();
    void refresh();
    void reconcileRows(const QHash<QString, QString> &computed, const QStringList &automatic);
    void compareWithWishes(const QHash<QString, QString> &computed);

    PageInspector *m_inspector;
    EditSteps *m_steps;
    StyleEditor m_editor;

    QString m_label;
    QList<StyleRow> m_rows;
    int m_nodeId = 0;
    int m_element = 0;
    QStringList m_automatic;
    QHash<QString, QString> m_computed;
    // By property.
    QHash<QString, Draft> m_drafts;
    std::optional<Line> m_line;
    // The property that somebody types into, or an empty one for the new line.
    std::optional<QString> m_edited;
    // Changed properties that the page showed with another value at the last look, and
    // those of them where that lasts. A value may just be on its way to the wished one.
    QSet<QString> m_different;
    QSet<QString> m_insisting;
    QTimer m_nextLook;

    // The size of the element on the page at the last look.
    QSizeF m_boxSize;

    // Counts selections and choices, including edits, to reject earlier answers.
    int m_selection = 0;
    bool m_refreshing = false;
    bool m_refreshAgain = false;
};

} // namespace wakaba
