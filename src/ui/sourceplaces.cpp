// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sourceplaces.h"

#include <QTextBoundaryFinder>
#include <QVariantMap>

#include <algorithm>
#include <limits>

namespace wakaba {

using namespace Qt::StringLiterals;

QList<CodeSpan> codeSpans(const QVariantList &spans)
{
    QList<CodeSpan> code;
    code.reserve(spans.size());
    for (const QVariant &value : spans) {
        const QVariantMap span = value.toMap();
        const QString text = span.value(u"text"_s).toString();
        const QString kind = span.value(u"kind"_s).toString();
        const bool strong = kind == "tag"_L1 || kind == "attribute"_L1;
        code.append({text, strong, !text.isEmpty() && (strong || kind == "fold"_L1)});
    }
    return code;
}

SourcePlaces::SourcePlaces(QObject *parent) : QObject(parent) { }

SourcePlaces::~SourcePlaces() = default;

const CodePlaces &SourcePlaces::places() const
{
    if (!m_places)
        m_places = std::make_unique<CodePlaces>(codeSpans(m_spans), m_font, m_width);
    return *m_places;
}

QList<QRectF> SourcePlaces::boxes(int span) const
{
    return boxesOf(span, 0, std::numeric_limits<int>::max());
}

QList<QRectF> SourcePlaces::boxesOf(int span, int from, int to) const
{
    QList<QRectF> boxes = places().boxes(span, from, to);
    for (QRectF &box : boxes)
        box = {box.x(), box.y() * m_lineHeight, box.width(), m_lineHeight};
    return boxes;
}

QPointF SourcePlaces::cursor(int span, int letter) const
{
    const QPointF place = places().placeOf(span, letter);
    return {place.x(), place.y() * m_lineHeight};
}

int SourcePlaces::letterAt(int span, QPointF place) const
{
    return places().letterAt(span, {place.x(), place.y() / m_lineHeight});
}

QPoint SourcePlaces::wordAt(int span, int letter) const
{
    const QString text = m_spans.value(span).toMap().value(u"text"_s).toString();
    QTextBoundaryFinder words(QTextBoundaryFinder::Word, text);
    words.setPosition(std::clamp(letter, 0, int(text.size())));
    const qsizetype start = words.isAtBoundary() && letter < text.size()
            ? words.position()
            : words.toPreviousBoundary();
    const qsizetype end = words.toNextBoundary();
    return {int(std::max<qsizetype>(start, 0)), int(end < 0 ? text.size() : end)};
}

int SourcePlaces::pieceAt(QPointF place) const
{
    constexpr double reach = 6;
    int closest = -1;
    double distance = reach;
    for (int span = 0; span < m_spans.size(); ++span) {
        if (!m_spans.at(span).toMap().contains(u"node"_s))
            continue;
        const auto found = boxes(span);
        for (const QRectF &box : found) {
            if (place.y() < box.top() || place.y() >= box.bottom())
                continue;
            const double beside = std::max({0.0, box.left() - place.x(), place.x() - box.right()});
            if (beside < distance) {
                distance = beside;
                closest = span;
            }
        }
    }
    return closest;
}

} // namespace wakaba
