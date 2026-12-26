// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sourcemeasure.h"

#include <QVariantMap>

#include <algorithm>

namespace wakaba {

using namespace Qt::StringLiterals;

namespace {

// The spans of a row as SourceMarkup.lineMarkup() marks them.
QList<CodeSpan> codeSpans(const QVariantList &spans)
{
    QList<CodeSpan> code;
    code.reserve(spans.size());
    for (const QVariant &value : spans) {
        const QVariantMap span = value.toMap();
        const QString kind = span.value(u"kind"_s).toString();
        const bool strong = kind == "tag"_L1 || kind == "attribute"_L1;
        code.append({span.value(u"text"_s).toString(), strong, strong || kind == "fold"_L1});
    }
    return code;
}

} // namespace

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
    const double room = std::max(1.0, width - m_start - m_end - line.indent * m_indent);
    return wrap().lineCount(line.code, room) * m_lineHeight + m_padding;
}

} // namespace wakaba
