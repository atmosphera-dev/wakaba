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

public:
    enum Role {
        PropertyRole = Qt::UserRole + 1,
        // As shown: "48px", "#263653", "10px 20px".
        ValueRole,
        // "number", "color" or "text". Text can't be changed.
        KindRole,
        NumberRole,
        UnitRole,
        // In the form of a QML color: #RRGGBB, or #AARRGGBB when not opaque.
        ColorRole,
        // The value before the first change, empty when unchanged.
        PreviousRole,
        // Whether the page keeps its own value although it took the change, for example
        // because a rule of it says !important.
        // Confirmed on a second computed read: a returned number alone is not this notice.
        InsistsRole,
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
    // Takes a QML color, or a text in the form of ColorRole.
    Q_INVOKABLE void setColor(int row, const QString &color);
    Q_INVOKABLE void undo(int row);

signals:
    void labelChanged();
    // See choose().
    void chosen(int nodeId);
    // An element got its first change, or its last one was undone. After the document was
    // read again, the changed elements are told again with their new node ids.
    void elementChanged(int nodeId, bool changed);

private:
    // What has to be known about an element before it can be shown.
    struct Reading;

    bool isRow(int row) const { return row >= 0 && row < m_rows.size(); }
    std::optional<StyleValue> previousOf(const QString &property) const;
    void select();
    void chooseShown();
    void show(const Reading &reading);
    void showNothing();
    void changeTo(int row, const StyleValue &value);
    void noteStep(const StyleRow &shown, const QString &after);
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
