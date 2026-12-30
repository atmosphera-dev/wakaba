// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fakestylemodel.h"

#include "fakepages.h"

#include <QStringList>
#include <QVariantMap>

#include <utility>

using namespace Qt::StringLiterals;

namespace wakaba {

namespace {

QString sizeText(double size)
{
    return u"%1px"_s.arg(size);
}

QString colorText(const QColor &color)
{
    return color.name(QColor::HexRgb).toUpper();
}

} // namespace

int FakeStyleModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() || m_label.isEmpty() ? 0 : int(RowCount);
}

QVariant FakeStyleModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    const Style now = style();
    const bool isSize = index.row() == FontSize;
    switch (role) {
    case PropertyRole:
        return isSize ? u"font-size"_s : u"color"_s;
    case ValueRole:
        return isSize ? sizeText(now.fontSize) : colorText(now.color);
    case KindRole:
        return isSize ? u"number"_s : u"color"_s;
    case NumberRole:
        return isSize ? now.fontSize : QVariant();
    case UnitRole:
        return isSize ? u"px"_s : QString();
    case ColorRole:
        return isSize ? QVariant() : now.color;
    case PreviousRole:
        if (isSize)
            return now.fontSize == m_original.fontSize ? QString() : sizeText(m_original.fontSize);
        return now.color == m_original.color ? QString() : colorText(m_original.color);
    case PiecesRole:
        return QVariantList{QVariantMap{
                {u"text"_s, index.row() == m_draftRow ? m_draft : shownText(index.row())},
                {u"unit"_s, isSize ? u"px"_s : QString()},
                {u"number"_s, now.fontSize},
                {u"isNumber"_s, isSize},
                {u"wrong"_s, index.row() == m_draftRow && !m_problem.isEmpty()}}};
    case EditedRole:
        return index.row() == m_edited ? 0 : -1;
    case ProblemRole:
        return index.row() == m_draftRow ? m_problem : QString();
    case ChangedRole:
        return isSize ? now.fontSize != m_original.fontSize : now.color != m_original.color;
    }
    return {};
}

QHash<int, QByteArray> FakeStyleModel::roleNames() const
{
    return {
            {PropertyRole, "property"}, {ValueRole, "value"},     {KindRole, "kind"},
            {NumberRole, "number"},     {UnitRole, "unit"},       {ColorRole, "color"},
            {PreviousRole, "previous"}, {PiecesRole, "pieces"},   {EditedRole, "edited"},
            {ProblemRole, "problem"},   {ChangedRole, "changed"},
    };
}

void FakeStyleModel::setPage(const QString &page)
{
    if (m_page == page)
        return;
    m_page = page;
    m_changes.clear();
    load();
    emit pageChanged();
}

void FakeStyleModel::setNodeId(int nodeId)
{
    if (m_nodeId == nodeId)
        return;
    m_nodeId = nodeId;
    load();
    emit nodeIdChanged();
}

void FakeStyleModel::load()
{
    leave();
    m_draftRow = NoRow;
    m_problem.clear();
    beginResetModel();
    m_label.clear();
    m_original = {};
    const QList<FakeElement> elements = fakePage(m_page);
    for (const FakeElement &element : elements) {
        if (element.nodeId == m_nodeId) {
            m_label = element.tag;
            m_original = {element.fontSize, element.color};
        }
    }
    endResetModel();
    emit labelChanged();
}

void FakeStyleModel::setNumber(int row, double value)
{
    Style changed = style();
    if (row != FontSize || m_label.isEmpty())
        return;
    changed.fontSize = value;
    change(changed, row);
}

void FakeStyleModel::setColor(int row, const QColor &color)
{
    Style changed = style();
    if (row != Color || m_label.isEmpty())
        return;
    changed.color = color;
    change(changed, row);
}

QString FakeStyleModel::shownText(int row) const
{
    return row == FontSize ? QString::number(style().fontSize) : colorText(style().color);
}

QVariant FakeStyleModel::startEdit(int row, int)
{
    endEdit();
    if (m_draftRow != row || m_problem.isEmpty())
        m_draft = shownText(row);
    m_draftRow = row;
    m_edited = row;
    m_before = style();
    emit dataChanged(index(row), index(row));
    emit editingChanged();
    return m_draft;
}

QString FakeStyleModel::startLine()
{
    endEdit();
    m_hasLine = true;
    m_edited = LineRow;
    emit lineChanged();
    emit editingChanged();
    return m_lineText;
}

void FakeStyleModel::edit(const QString &text)
{
    if (m_edited == LineRow) {
        m_lineText = text;
        m_lineProblem = text.contains(u':') ? QString() : m_lineProblem;
        emit lineChanged();
        return;
    }
    if (m_edited == NoRow)
        return;
    m_draft = text;
    Style changed = style();
    bool fits = false;
    if (m_edited == FontSize) {
        const double size = text.toDouble(&fits);
        changed.fontSize = fits ? size : changed.fontSize;
        m_problem = fits || text.isEmpty() ? QString() : u"size"_s;
    } else {
        fits = QColor::isValidColorName(text);
        changed.color = fits ? QColor(text) : changed.color;
        m_problem = fits || text.isEmpty() ? QString() : u"color"_s;
    }
    change(changed, m_edited);
}

void FakeStyleModel::leave()
{
    if (std::exchange(m_edited, NoRow) != NoRow)
        emit editingChanged();
}

void FakeStyleModel::endEdit()
{
    if (m_edited == LineRow) {
        m_lineProblem = m_lineText.contains(u':') || m_lineText.isEmpty() ? QString() : u"line"_s;
        m_hasLine = !m_lineProblem.isEmpty();
        m_lineText = m_hasLine ? m_lineText : QString();
        emit lineChanged();
    }
    const int row = m_edited;
    leave();
    if (row >= 0) {
        if (m_problem.isEmpty())
            m_draftRow = NoRow;
        emit dataChanged(index(row), index(row));
    }
}

void FakeStyleModel::cancelEdit()
{
    const int row = m_edited;
    leave();
    if (row == LineRow) {
        undoLine();
    } else if (row >= 0) {
        m_draftRow = NoRow;
        m_problem.clear();
        change(m_before, row);
    }
}

void FakeStyleModel::undoLine()
{
    leave();
    m_hasLine = false;
    m_lineText.clear();
    m_lineProblem.clear();
    emit lineChanged();
}

void FakeStyleModel::undo(int row)
{
    if (m_draftRow == row) {
        m_draftRow = NoRow;
        m_problem.clear();
    }
    Style changed = style();
    if (row == FontSize)
        changed.fontSize = m_original.fontSize;
    else if (row == Color)
        changed.color = m_original.color;
    change(changed, row);
}

void FakeStyleModel::change(const Style &style, int row)
{
    m_changes.insert(m_nodeId, style);
    emit dataChanged(index(row), index(row));

    QStringList parts;
    if (style.fontSize != m_original.fontSize)
        parts << u"font-size: %1;"_s.arg(sizeText(style.fontSize));
    if (style.color != m_original.color)
        parts << u"color: %1;"_s.arg(colorText(style.color));
    emit inlineStyleChanged(m_nodeId, parts.join(u' '));
}

} // namespace wakaba
