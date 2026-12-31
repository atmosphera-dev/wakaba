// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QFont>
#include <QHash>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QString>

#include <memory>

QT_BEGIN_NAMESPACE
class QTextLayout;
QT_END_NAMESPACE

namespace wakaba {

// A piece of a line of code.
struct CodeSpan
{
    QString text;
    // In bold letters.
    bool strong = false;
    // Between two tags in the markup, as strong ones are and links.
    bool tagged = false;

    bool operator==(const CodeSpan &) const = default;
};

// What a Text item shows of these spans when it gets them as SourceMarkup.lineMarkup() writes
// them: tabs are four spaces, a run of spaces ends in an ordinary one and doesn't break before
// it, other white space counts as one space, and lines end in a LineSeparator. Qt leaves out
// spaces at the start and the end of the text and after a tag that a space stands before.
QList<CodeSpan> shownSpans(const QList<CodeSpan> &spans);

// Where the letters of a piece of code are once it is broken into lines of a width. Places have
// pixels to the right and lines down: 1.5 is the middle of the second line.
class CodePlaces
{
public:
    CodePlaces(const QList<CodeSpan> &spans, const QFont &font, double width);
    ~CodePlaces();

    // What the letters of a span from one up to another take up: one box for each line that they
    // are on, or several, from left to right, where writing of both directions meets. Without
    // letters there is one that has no width.
    QList<QRectF> boxes(int span, int from, int to) const;
    // The place before a letter of a span. The number after the last one gives its end.
    QPointF placeOf(int span, int letter) const;
    // The letter of a span before which this place is, or closest to it.
    int letterAt(int span, QPointF place) const;

private:
    struct Range
    {
        int start = 0;
        int length = 0;
    };

    std::unique_ptr<QTextLayout> m_layout;
    // Whether anything in it may run from right to left.
    bool m_mayRunLeft = false;
    // Where each span is in the text of the layout.
    QList<Range> m_spans;
};

// Says how many lines a piece of code takes at a width, as Qt breaks it in a Text item with
// Text.Wrap and Text.NativeRendering.
//
// Almost all code is in letters of one width, so what fits on a line can be counted. Most of it
// is one line, and that needs no more than a comparison. Everything else is left to Qt itself.
//
// Measuring once and counting for each width follows Pretext by Cheng Lou,
// https://github.com/chenglou/pretext, as anthracite does. No code was taken from either.
class CodeWrap
{
public:
    explicit CodeWrap(const QFont &font);

    // What is known about a piece of code before its width is.
    class Measured
    {
    public:
        // Whether its letters are not all of one width, so that only Qt can break it.
        bool isForQt() const { return !m_spans.isEmpty(); }

    private:
        friend class CodeWrap;

        // What stays together on a line if it can.
        struct Piece
        {
            // The first letter, how many there are, and how many spaces come after them.
            int start = 0;
            int letters = 0;
            int spaces = 0;
            // The line ends here whatever its width is.
            bool ends = false;
        };

        QString m_text;
        // Letters that reach out of their places, and how far. Such a letter needs more room
        // at the end of a line.
        QHash<int, double> m_reaching;
        // Only for Qt.
        QList<CodeSpan> m_spans;
        // Up to this width, if there is one, everything is on one line. Found out when it is
        // needed, and so are the pieces.
        mutable double m_oneLine = -1;
        mutable QList<Piece> m_pieces;
    };

    Measured measure(const QList<CodeSpan> &spans) const;
    int lineCount(const Measured &code, double width) const;
    // The same, always by Qt.
    int lineCountByQt(const QList<CodeSpan> &shown, double width) const;

    double letterWidth() const { return m_letter; }

private:
    // Whether a letter takes as much room as all others, wherever it stands, and how far it
    // reaches out of its place then.
    struct Letter
    {
        bool plain = false;
        double reach = 0;
    };

    Letter letter(QChar letter, bool strong) const;
    double oneLineWidth(const Measured &code) const;
    double widthOf(const Measured &code, int start, int letters) const;
    static QList<Measured::Piece> piecesOf(const QString &text);

    QFont m_font;
    // The width of a letter, or 0 when not all have the same.
    double m_letter = 0;
    mutable QHash<uint, Letter> m_letters;
};

} // namespace wakaba
