// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sourcemeasure.h"

#include "sourceplaces.h"

#include <QTextLayout>
#include <QVariantMap>

#include <algorithm>

namespace wakaba {

using namespace Qt::StringLiterals;

// How many lines a text takes in a Text with Text.Wrap.
static int wrappedLines(const QString &text, const QFont &font, double width)
{
    QTextLayout layout(text, font);
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(option);
    layout.beginLayout();
    for (QTextLine line = layout.createLine(); line.isValid(); line = layout.createLine())
        line.setLineWidth(width);
    layout.endLayout();
    return layout.lineCount();
}

void SourceMeasure::setFont(const QFont &font)
{
    if (m_font == font)
        return;
    m_font = font;
    // Lines that were measured with the old one are of no use. Whoever hears of the change
    // resets the rows.
    m_wrap.reset();
    emit changed();
}

const CodeWrap &SourceMeasure::wrap() const
{
    if (!m_wrap)
        m_wrap.emplace(m_font);
    return *m_wrap;
}

void SourceMeasure::reset(const QAbstractItemModel *model)
{
    m_lines.clear();
    if (!model)
        return;
    m_spansRole = model->roleNames().key("spans", -1);
    m_indentRole = model->roleNames().key("indent", -1);
    m_remarkRole = model->roleNames().key("remark", -1);
    m_replacedRole = model->roleNames().key("replaced", -1);
    insert(*model, 0, model->rowCount());
}

void SourceMeasure::insert(const QAbstractItemModel &model, int row, int count)
{
    m_lines.insert(row, count, Line());
    update(model, row, count);
}

void SourceMeasure::remove(int row, int count)
{
    m_lines.remove(row, count);
}

void SourceMeasure::update(const QAbstractItemModel &model, int row, int count)
{
    for (int i = row; i < row + count; ++i)
        m_lines[i] = lineOf(model, i);
}

SourceMeasure::Line SourceMeasure::lineOf(const QAbstractItemModel &model, int row) const
{
    const QModelIndex index = model.index(row, 0);
    const QVariantList spans = index.data(m_spansRole).toList();
    Line line;
    line.indent = index.data(m_indentRole).toInt();
    line.remark = index.data(m_remarkRole).toString();
    line.replaced = index.data(m_replacedRole).toBool();
    // The same as SourceMarkup.isFoldOnly().
    line.foldOnly =
            spans.size() == 1 && spans.first().toMap().value(u"kind"_s).toString() == "fold"_L1;
    if (!line.foldOnly)
        line.code = wrap().measure(codeSpans(spans));
    return line;
}

double SourceMeasure::height(int row, double width) const
{
    const Line &line = m_lines.at(row);
    if (line.foldOnly)
        return m_foldHeight;
    const double room = std::max(1.0, width - m_start - m_end - indentAt(line.indent, width));
    const double code = wrap().lineCount(line.code, room) * m_lineHeight + m_padding;
    if (line.remark.isEmpty())
        return code;
    return code + m_remarkAbove + remarkHeight(line.remark, line.replaced, line.indent, width)
            + m_remarkBelow;
}

double SourceMeasure::indentAt(int level, double width) const
{
    const double wanted = level * m_indent;
    const double half = width * m_indentShare / 2;
    // The first half of the room is given out as wanted, and the rest never runs out.
    if (wanted <= half || half <= 0)
        return half <= 0 ? 0 : wanted;
    return std::floor(half + half * (1 - std::exp((half - wanted) / half)));
}

double SourceMeasure::remarkHeight(const QString &text, bool hasButton, int indent,
                                   double width) const
{
    if (text.isEmpty())
        return 0;
    const double room =
            width - m_start - indentAt(indent, width) - m_remarkEnd - 2 * m_remarkPadding;
    const int lines = wrappedLines(text, m_remarkFont, std::max(1.0, room)) + (hasButton ? 1 : 0);
    return lines * m_remarkLine + 2 * m_remarkPadding;
}

} // namespace wakaba
