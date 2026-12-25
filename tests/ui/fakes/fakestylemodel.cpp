// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fakestylemodel.h"

#include "fakepages.h"

#include <QStringList>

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
    }
    return {};
}

QHash<int, QByteArray> FakeStyleModel::roleNames() const
{
    return {
            {PropertyRole, "property"}, {ValueRole, "value"}, {KindRole, "kind"},
            {NumberRole, "number"},     {UnitRole, "unit"},   {ColorRole, "color"},
            {PreviousRole, "previous"},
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

void FakeStyleModel::undo(int row)
{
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
