// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "codewrap.h"

#include <QFont>
#include <QObject>
#include <QPoint>
#include <QPointF>
#include <QRectF>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

namespace wakaba {

// The spans of a source row as SourceMarkup.lineMarkup() writes them, for what has to agree with
// a Text item that shows them. An empty span isn't written, but keeps its number.
QList<CodeSpan> codeSpans(const QVariantList &spans);

// Where the pieces of a source line are that can be edited. Everything is in the coordinates of
// the text item that shows the line at this width.
class SourcePlaces : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // As the source model has them; see SourceModel::SpansRole.
    Q_PROPERTY(QVariantList spans MEMBER m_spans WRITE setSpans NOTIFY changed)
    Q_PROPERTY(QFont font MEMBER m_font WRITE setFont NOTIFY changed)
    Q_PROPERTY(double width MEMBER m_width WRITE setWidth NOTIFY changed)
    Q_PROPERTY(double lineHeight MEMBER m_lineHeight WRITE setLineHeight NOTIFY changed)
    // Goes up whenever the answers can be different.
    Q_PROPERTY(int version READ version NOTIFY changed)

public:
    explicit SourcePlaces(QObject *parent = nullptr);
    ~SourcePlaces() override;

    void setSpans(const QVariantList &spans) { set(m_spans, spans); }
    void setFont(const QFont &font) { set(m_font, font); }
    void setWidth(double width) { set(m_width, width); }
    void setLineHeight(double height) { set(m_lineHeight, height); }
    int version() const { return m_version; }

    // One box for each line that a span is on.
    Q_INVOKABLE QList<QRectF> boxes(int span) const;
    // The same for a part of it, from one letter up to another.
    Q_INVOKABLE QList<QRectF> boxesOf(int span, int from, int to) const;
    // Before this letter of a span.
    Q_INVOKABLE QPointF cursor(int span, int letter) const;
    Q_INVOKABLE int letterAt(int span, QPointF place) const;
    // The word that a letter of a span is in, as its first letter and the one after its last.
    Q_INVOKABLE QPoint wordAt(int span, int letter) const;
    // The number of the span at this place that can be edited, or -1. A little beside it counts
    // too, or nobody would find an empty one.
    Q_INVOKABLE int pieceAt(QPointF place) const;

signals:
    void changed();

private:
    // The old places have to go before anybody hears of the change.
    template <typename Value>
    void set(Value &member, const Value &value)
    {
        if (member == value)
            return;
        member = value;
        ++m_version;
        m_places.reset();
        emit changed();
    }
    const CodePlaces &places() const;

    QVariantList m_spans;
    QFont m_font;
    double m_width = 0;
    double m_lineHeight = 1;
    int m_version = 0;
    // Made when somebody asks: most lines are only looked at.
    mutable std::unique_ptr<CodePlaces> m_places;
};

} // namespace wakaba
