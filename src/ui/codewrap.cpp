// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "codewrap.h"

#include <QGlyphRun>
#include <QTextBoundaryFinder>
#include <QTextLayout>
#include <QTextOption>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace wakaba {

using namespace Qt::StringLiterals;

namespace {

const QChar noBreakSpace(QChar::Nbsp);

QFont strongFont(QFont font)
{
    font.setWeight(QFont::Bold);
    return font;
}

// Lays the text out the way a Text item does, and calls line for each line of it.
template <typename Line>
void layOut(QTextLayout &layout, const QList<CodeSpan> &spans, const QFont &font, double width,
            Line line)
{
    QString text;
    QList<QTextLayout::FormatRange> formats;
    for (const CodeSpan &span : spans) {
        if (span.strong && !span.text.isEmpty()) {
            QTextLayout::FormatRange range;
            range.start = int(text.size());
            range.length = int(span.text.size());
            range.format.setFontWeight(QFont::Bold);
            formats.append(range);
        }
        text += span.text;
    }
    layout.setText(text);
    layout.setFont(font);
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(option);
    layout.setFormats(formats);
    layout.beginLayout();
    for (QTextLine next = layout.createLine(); next.isValid(); next = layout.createLine()) {
        next.setLineWidth(width);
        line(next);
        // Nothing comes after a line's end that is the text's end.
        if (next.textStart() + next.textLength() >= text.size())
            break;
    }
    layout.endLayout();
}

template <typename Line>
void layOut(const QList<CodeSpan> &spans, const QFont &font, double width, Line line)
{
    QTextLayout layout;
    layOut(layout, spans, font, width, line);
}

double advanceOf(const QString &text, const QFont &font)
{
    double width = 0;
    layOut({{text}}, font, 1e6,
           [&width](const QTextLine &line) { width += line.horizontalAdvance(); });
    return width;
}

} // namespace

QList<CodeSpan> shownSpans(const QList<CodeSpan> &spans)
{
    QList<CodeSpan> shown;
    // A space is only written when something follows. After some places none is.
    bool waiting = false;
    bool spaceless = true;
    CodeSpan *out = nullptr;
    const auto write = [&](QChar letter) {
        if (std::exchange(waiting, false))
            out->text += u' ';
        out->text += letter;
        spaceless = false;
    };
    const auto passTag = [&] {
        if (std::exchange(waiting, false)) {
            out->text += u' ';
            spaceless = true;
        }
    };
    for (const CodeSpan &span : spans) {
        shown.append({{}, span.strong, span.tagged});
        out = &shown.last();
        if (span.tagged)
            passTag();
        QString text = span.text;
        text.replace(u'\t', "    "_L1).replace("\r\n"_L1, "\n"_L1);
        for (qsizetype i = 0; i < text.size();) {
            const QChar letter = text.at(i);
            if (letter == u'\n') {
                passTag();
                out->text += QChar(QChar::LineSeparator);
                spaceless = true;
                ++i;
            } else if (letter == u' ' && i + 1 < text.size() && text.at(i + 1) == u' ') {
                write(noBreakSpace);
                ++i;
            } else if (letter.isSpace()) {
                waiting = !spaceless;
                // Up to the next run of spaces.
                for (++i; i < text.size() && text.at(i).isSpace() && text.at(i) != u'\n'
                     && !QStringView(text).sliced(i).startsWith("  "_L1);)
                    ++i;
            } else {
                write(letter);
                ++i;
            }
        }
        if (span.tagged)
            passTag();
    }
    return shown;
}

namespace {

// Everything else is written from left to right.
bool mayRunLeft(const QString &text)
{
    const QList<uint> letters = text.toUcs4();
    return std::any_of(letters.begin(), letters.end(), [](uint letter) {
        switch (QChar::direction(letter)) {
        case QChar::DirR:
        case QChar::DirAL:
        case QChar::DirRLE:
        case QChar::DirRLO:
        case QChar::DirRLI:
            return true;
        default:
            return false;
        }
    });
}

// From where to where the letters of a line are, from left to right. A cursor doesn't tell that
// in a line of both directions: where they meet, it stands beside the letter before it.
QList<std::pair<double, double>> stretches(const QTextLine &line, int first, int last)
{
    QList<std::pair<double, double>> letters;
    const auto runs = line.glyphRuns(first, last - first);
    for (const QGlyphRun &run : runs) {
        const QRectF box = run.boundingRect();
        letters.append({box.left(), box.right()});
    }
    std::sort(letters.begin(), letters.end());
    QList<std::pair<double, double>> joined;
    for (const auto &letter : std::as_const(letters)) {
        // Rounding may leave a gap.
        constexpr double gap = 0.5;
        if (!joined.isEmpty() && letter.first <= joined.last().second + gap)
            joined.last().second = std::max(joined.last().second, letter.second);
        else
            joined.append(letter);
    }
    return joined;
}

} // namespace

CodePlaces::CodePlaces(const QList<CodeSpan> &spans, const QFont &font, double width)
    : m_layout(std::make_unique<QTextLayout>())
{
    const QList<CodeSpan> shown = shownSpans(spans);
    int start = 0;
    for (const CodeSpan &span : shown) {
        m_mayRunLeft = m_mayRunLeft || mayRunLeft(span.text);
        m_spans.append({start, int(span.text.size())});
        start += int(span.text.size());
    }
    layOut(*m_layout, shown, font, std::max(1.0, width), [](const QTextLine &) { });
}

CodePlaces::~CodePlaces() = default;

QList<QRectF> CodePlaces::boxes(int span, int from, int to) const
{
    const Range range = m_spans.value(span);
    const int start = range.start + std::clamp(from, 0, range.length);
    const int end = range.start + std::clamp(to, 0, range.length);
    QList<QRectF> boxes;
    for (int i = 0; i < m_layout->lineCount(); ++i) {
        const QTextLine line = m_layout->lineAt(i);
        const int first = std::max(start, line.textStart());
        const int last = std::min(end, line.textStart() + line.textLength());
        if (first >= last)
            continue;
        if (m_mayRunLeft) {
            const auto found = stretches(line, first, last);
            for (const auto &[begin, finish] : found)
                boxes.append({begin, double(i), finish - begin, 1});
            continue;
        }
        const double left = line.cursorToX(first);
        boxes.append({left, double(i), line.cursorToX(last) - left, 1});
    }
    if (boxes.isEmpty())
        boxes.append(QRectF(placeOf(span, from), QSizeF(0, 1)));
    return boxes;
}

QPointF CodePlaces::placeOf(int span, int letter) const
{
    const Range range = m_spans.value(span);
    const int position = range.start + std::clamp(letter, 0, range.length);
    const QTextLine line = m_layout->lineForTextPosition(position);
    if (!line.isValid())
        return {};
    return {line.cursorToX(position), double(line.lineNumber())};
}

int CodePlaces::letterAt(int span, QPointF place) const
{
    const Range range = m_spans.value(span);
    if (m_layout->lineCount() == 0)
        return 0;
    const int number = std::clamp(int(std::floor(place.y())), 0, m_layout->lineCount() - 1);
    const int position = m_layout->lineAt(number).xToCursor(place.x());
    return std::clamp(position - range.start, 0, range.length);
}

CodeWrap::CodeWrap(const QFont &font) : m_font(font)
{
    const QString sample(100, u'x');
    const double plain = advanceOf(sample, m_font) / sample.size();
    const double strong = advanceOf(sample, strongFont(m_font)) / sample.size();
    if (plain > 0 && qFuzzyCompare(plain, strong))
        m_letter = plain;
}

CodeWrap::Letter CodeWrap::letter(QChar letter, bool strong) const
{
    const uint key = uint(letter.unicode()) << 1 | uint(strong);
    const auto known = m_letters.constFind(key);
    if (known != m_letters.cend())
        return *known;

    Letter found;
    // Scripts whose letters join or go the other way are nothing for counting.
    const QChar::Script script = letter.script();
    const bool simple = script == QChar::Script_Latin || script == QChar::Script_Greek
            || script == QChar::Script_Cyrillic || script == QChar::Script_Common;
    if (simple
        && (letter == u' ' || letter == noBreakSpace || letter.isLetterOrNumber()
            || letter.isPunct() || letter.isSymbol())) {
        const QString sample(16, letter);
        double width = 0;
        double drawn = 0;
        layOut({{sample}}, strong ? strongFont(m_font) : m_font, 1e6, [&](const QTextLine &line) {
            width += line.horizontalAdvance();
            drawn = std::max(drawn, line.naturalTextWidth());
        });
        found.plain = qAbs(width - 16 * m_letter) < 0.01;
        found.reach = letter == u' ' ? 0 : std::max(0.0, drawn - width);
    }
    m_letters.insert(key, found);
    return found;
}

CodeWrap::Measured CodeWrap::measure(const QList<CodeSpan> &spans) const
{
    Measured measured;
    const QList<CodeSpan> shown = shownSpans(spans);
    bool plain = m_letter > 0;
    for (const CodeSpan &span : shown) {
        for (const QChar next : span.text) {
            const Letter known =
                    next == QChar::LineSeparator ? Letter{true, 0} : letter(next, span.strong);
            plain = plain && known.plain;
            if (known.reach > 0)
                measured.m_reaching.insert(int(measured.m_text.size()), known.reach);
            measured.m_text += next;
        }
    }
    if (!plain)
        measured.m_spans = shown;
    return measured;
}

// Places where a line may end: after each space, where it has to, and where Unicode says so. Qt
// breaks after a space also where Unicode doesn't, as before a slash.
QList<CodeWrap::Measured::Piece> CodeWrap::piecesOf(const QString &text)
{
    QList<Measured::Piece> pieces;
    QTextBoundaryFinder breaks(QTextBoundaryFinder::Line, text);
    qsizetype next = 0;
    for (qsizetype start = 0; start < text.size();) {
        while (next >= 0 && next <= start)
            next = breaks.toNextBoundary();
        qsizetype end = next < 0 ? text.size() : next;
        for (qsizetype i = start; i < end; ++i) {
            if (text.at(i) == u' ' || text.at(i) == QChar::LineSeparator)
                end = i + 1;
        }

        Measured::Piece piece{.start = int(start)};
        qsizetype last = end;
        if (text.at(last - 1) == QChar::LineSeparator) {
            piece.ends = true;
            --last;
        }
        while (last > start && text.at(last - 1) == u' ') {
            ++piece.spaces;
            --last;
        }
        piece.letters = int(last - start);
        pieces.append(piece);
        start = end;
    }
    return pieces;
}

// How much room some letters need on a line that ends after them.
double CodeWrap::widthOf(const Measured &code, int start, int letters) const
{
    return letters * m_letter + code.m_reaching.value(start + letters - 1);
}

// How wide a view has to be to show everything on one line. Infinite when there are more.
double CodeWrap::oneLineWidth(const Measured &code) const
{
    if (code.m_text.contains(QChar::LineSeparator))
        return std::numeric_limits<double>::infinity();
    if (!code.isForQt())
        return widthOf(code, 0, int(code.m_text.size()));
    double width = 0;
    layOut(code.m_spans, m_font, 1e6,
           [&width](const QTextLine &line) { width = line.naturalTextWidth(); });
    return width;
}

int CodeWrap::lineCount(const Measured &code, double width) const
{
    // Widths don't come out exactly as they went in.
    const double room = width + 1e-6;
    if (code.m_oneLine < 0)
        code.m_oneLine = oneLineWidth(code);
    if (code.m_oneLine <= room)
        return 1;
    if (code.isForQt())
        return lineCountByQt(code.m_spans, width);

    if (code.m_pieces.isEmpty())
        code.m_pieces = piecesOf(code.m_text);
    const int most = std::max(1, int(room / m_letter));
    int lines = 1;
    // Letters on the line so far with the spaces between them and after them.
    int used = 0;
    for (const Measured::Piece &piece : std::as_const(code.m_pieces)) {
        int start = piece.start;
        int letters = piece.letters;
        if (letters > 0 && used > 0 && used * m_letter + widthOf(code, start, letters) > room) {
            ++lines;
            used = 0;
        }
        // What is too long for a line of its own goes on in the next ones.
        while (letters > 1 && used == 0 && widthOf(code, start, letters) > room) {
            const int taken = most > 1 && widthOf(code, start, most) > room ? most - 1 : most;
            start += taken;
            letters -= taken;
            ++lines;
        }
        used += letters + piece.spaces;
        if (piece.ends && &piece != &code.m_pieces.last()) {
            ++lines;
            used = 0;
        }
    }
    return lines;
}

int CodeWrap::lineCountByQt(const QList<CodeSpan> &shown, double width) const
{
    int lines = 0;
    layOut(shown, m_font, width, [&lines](const QTextLine &) { ++lines; });
    // Also an empty text has a line.
    return std::max(1, lines);
}

} // namespace wakaba
