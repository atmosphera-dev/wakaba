// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fakesourcemodel.h"

#include "fakepages.h"

#include <QVariantMap>

using namespace Qt::StringLiterals;

namespace wakaba {

namespace {

const int PictureLines = 3;

QVariantMap lineSpan(const char *kind, const QString &text)
{
    return {{u"kind"_s, QString::fromLatin1(kind)}, {u"text"_s, text}};
}

// The text of an element has a node of its own.
QVariantMap textSpan(int nodeId, const QString &text)
{
    QVariantMap span = lineSpan("text", text);
    span.insert(u"node"_s, 1000 + nodeId);
    span.insert(u"attribute"_s, QString());
    span.insert(u"start"_s, 0);
    return span;
}

QVariantList elementSpans(const FakeElement &element, const QString &style)
{
    QVariantList spans{lineSpan("tag", u'<' + element.tag)};
    if (!element.attributes.isEmpty())
        spans << lineSpan("attribute", u' ' + element.attributes);
    if (!style.isEmpty())
        spans << lineSpan("attribute", u" style=\"%1\""_s.arg(style));
    spans << lineSpan("tag", u">"_s) << textSpan(element.nodeId, element.text)
          << lineSpan("tag", u"</%1>"_s.arg(element.tag));
    return spans;
}

QVariantList foldSpans(bool folded)
{
    return {lineSpan("fold",
                     folded ? u"+ Show <svg> picture code"_s : u"- Hide <svg> picture code"_s)};
}

} // namespace

int FakeSourceModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_lines.size());
}

QVariant FakeSourceModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    const Line &line = m_lines.at(index.row());
    switch (role) {
    case NodeIdRole:
        return line.nodeId;
    case IndentRole:
        return line.indent;
    case SpansRole:
        return line.spans;
    case FoldIdRole:
        return line.foldId;
    case FoldedRole:
        return line.folded;
    case ChangedRole:
        return line.changed;
    case RemarkRole:
        return line.remark;
    case ReplacedRole:
        return line.replaced;
    }
    return {};
}

QHash<int, QByteArray> FakeSourceModel::roleNames() const
{
    return {
            {NodeIdRole, "nodeId"}, {IndentRole, "indent"},     {SpansRole, "spans"},
            {FoldIdRole, "foldId"}, {FoldedRole, "folded"},     {ChangedRole, "changed"},
            {RemarkRole, "remark"}, {ReplacedRole, "replaced"},
    };
}

void FakeSourceModel::setPage(const QString &page)
{
    if (m_page == page)
        return;
    endEdit();
    beginResetModel();
    m_page = page;
    m_lines.clear();
    const QList<FakeElement> elements = fakePage(page);
    for (const FakeElement &element : elements) {
        if (element.tag == u"article")
            m_lines << Line{element.nodeId, 0, {lineSpan("tag", u"<article>"_s)}};
        else if (element.tag == u"svg")
            m_lines << Line{element.nodeId, 1, foldSpans(true), element.nodeId, true};
        else
            m_lines << Line{element.nodeId, 1, elementSpans(element, {})};
    }
    if (!elements.isEmpty())
        m_lines << Line{elements.first().nodeId, 0, {lineSpan("tag", u"</article>"_s)}};
    endResetModel();
    emit pageChanged();
}

void FakeSourceModel::setRemark(int row, int span, const QString &remark)
{
    Line &line = m_lines[row];
    line.remark = remark;
    QVariantMap piece = line.spans.at(span).toMap();
    piece.insert(u"wrong"_s, !remark.isEmpty());
    line.spans[span] = piece;
    emit dataChanged(index(row), index(row), {SpansRole, RemarkRole});
}

void FakeSourceModel::setReplaced(int row, bool replaced)
{
    m_lines[row].remark = replaced ? u"The page changed this."_s : QString();
    m_lines[row].replaced = replaced;
    emit dataChanged(index(row), index(row), {RemarkRole, ReplacedRole});
}

int FakeSourceModel::rowOfFold(int foldId) const
{
    for (int row = 0; row < m_lines.size(); ++row) {
        if (foldId != 0 && m_lines.at(row).foldId == foldId)
            return row;
    }
    return -1;
}

void FakeSourceModel::toggleFold(int foldId)
{
    const int row = rowOfFold(foldId);
    if (row < 0)
        return;
    Line &fold = m_lines[row];
    fold.folded = !fold.folded;
    fold.spans = foldSpans(fold.folded);
    const Line line = fold;
    emit dataChanged(index(row), index(row), {SpansRole, FoldedRole});
    if (line.folded) {
        beginRemoveRows({}, row + 1, row + PictureLines);
        m_lines.remove(row + 1, PictureLines);
        endRemoveRows();
    } else {
        beginInsertRows({}, row + 1, row + PictureLines);
        for (int i = 0; i < PictureLines; ++i) {
            m_lines.insert(row + 1 + i,
                           Line{line.nodeId,
                                2,
                                {lineSpan("tag", u"<path"_s),
                                 lineSpan("attribute", u" d=\"M0 %1H1000\""_s.arg(100 * i)),
                                 lineSpan("tag", u">"_s)}});
        }
        endInsertRows();
    }
}

QVariant FakeSourceModel::startEdit(int nodeId, const QString &attribute, int start)
{
    endEdit();
    for (int row = 0; row < m_lines.size(); ++row) {
        const QVariantList &spans = m_lines.at(row).spans;
        for (int i = 0; i < spans.size(); ++i) {
            const QVariantMap span = spans.at(i).toMap();
            if (span.value(u"node"_s).toInt() != nodeId || span.value(u"attribute"_s) != attribute
                || span.value(u"start"_s).toInt() != start) {
                continue;
            }
            m_editedRow = row;
            m_editedSpan = i;
            m_textBefore = span.value(u"text"_s).toString();
            emit editingChanged();
            return m_textBefore;
        }
    }
    return {};
}

void FakeSourceModel::setEditedText(const QString &text)
{
    QVariantList &spans = m_lines[m_editedRow].spans;
    QVariantMap span = spans.at(m_editedSpan).toMap();
    span.insert(u"text"_s, text);
    spans[m_editedSpan] = span;
    emit dataChanged(index(m_editedRow), index(m_editedRow), {SpansRole});
}

void FakeSourceModel::edit(const QString &text)
{
    if (isEditing())
        setEditedText(text);
}

void FakeSourceModel::endEdit()
{
    if (!isEditing())
        return;
    m_editedRow = -1;
    emit editingChanged();
}

void FakeSourceModel::cancelEdit()
{
    edit(m_textBefore);
    endEdit();
}

int FakeSourceModel::firstRow(int nodeId) const
{
    for (int row = 0; row < m_lines.size(); ++row) {
        if (m_lines.at(row).nodeId == nodeId)
            return row;
    }
    return -1;
}

int FakeSourceModel::lastRow(int nodeId) const
{
    for (int row = int(m_lines.size()) - 1; row >= 0; --row) {
        if (m_lines.at(row).nodeId == nodeId)
            return row;
    }
    return -1;
}

void FakeSourceModel::setInlineStyle(int nodeId, const QString &style)
{
    const int row = firstRow(nodeId);
    const QList<FakeElement> elements = fakePage(m_page);
    for (const FakeElement &element : elements) {
        if (row < 0 || element.nodeId != nodeId || element.text.isEmpty())
            continue;
        m_lines[row].spans = elementSpans(element, style);
        m_lines[row].changed = !style.isEmpty();
        emit dataChanged(index(row), index(row), {SpansRole, ChangedRole});
    }
}

void FakeSourceModel::addLines(int count)
{
    if (count <= 0)
        return;
    const int row = qMin(2, int(m_lines.size()));
    beginInsertRows({}, row, row + count - 1);
    for (int i = 0; i < count; ++i)
        m_lines.insert(row + i, Line{100 + i, 1, {lineSpan("text", u"Line %1"_s.arg(i))}});
    endInsertRows();
}

void FakeSourceModel::addLine(int nodeId, int foldId, const QVariantList &spans)
{
    const int row = int(m_lines.size());
    beginInsertRows({}, row, row);
    m_lines << Line{nodeId, 1, spans, foldId, foldId != 0};
    endInsertRows();
}

} // namespace wakaba
