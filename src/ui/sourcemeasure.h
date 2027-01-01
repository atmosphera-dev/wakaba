// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "codewrap.h"
#include "rowmeasure.h"

#include <QFont>
#include <QList>

#include <optional>

namespace wakaba {

// The sizes of a SourceRow, and from them how high each line of the source is.
class SourceMeasure : public RowMeasure
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QFont font MEMBER m_font WRITE setFont NOTIFY changed)
    // The height of a line of text.
    Q_PROPERTY(double lineHeight MEMBER m_lineHeight NOTIFY changed)
    // Room above and below the text together.
    Q_PROPERTY(double padding MEMBER m_padding NOTIFY changed)
    // Where the text starts and how far before the end of the row it ends.
    Q_PROPERTY(double start MEMBER m_start NOTIFY changed)
    Q_PROPERTY(double end MEMBER m_end NOTIFY changed)
    // How much further in each step of indent starts.
    Q_PROPERTY(double indent MEMBER m_indent NOTIFY changed)
    // The part of the width that all the steps together can take.
    Q_PROPERTY(double indentShare MEMBER m_indentShare NOTIFY changed)
    // The height of a row that is only a fold.
    Q_PROPERTY(double foldHeight MEMBER m_foldHeight NOTIFY changed)
    // The note below a line: how far before the end of the row it ends, the room between its
    // edge and its text, and the room above and below it.
    Q_PROPERTY(QFont remarkFont MEMBER m_remarkFont NOTIFY changed)
    Q_PROPERTY(double remarkLine MEMBER m_remarkLine NOTIFY changed)
    Q_PROPERTY(double remarkEnd MEMBER m_remarkEnd NOTIFY changed)
    Q_PROPERTY(double remarkPadding MEMBER m_remarkPadding NOTIFY changed)
    Q_PROPERTY(double remarkAbove MEMBER m_remarkAbove NOTIFY changed)
    Q_PROPERTY(double remarkBelow MEMBER m_remarkBelow NOTIFY changed)

public:
    using RowMeasure::RowMeasure;

    void setFont(const QFont &font);

    void reset(const QAbstractItemModel *model) override;
    void insert(const QAbstractItemModel &model, int row, int count) override;
    void remove(int row, int count) override;
    void update(const QAbstractItemModel &model, int row, int count) override;
    double height(int row, double width) const override;
    // How far in a line starts in a row of this width. With little room, deep steps get smaller,
    // but every line still starts further in than the one around it, or at the same place.
    Q_INVOKABLE double indentAt(int level, double width) const;
    // How high the note with this text is in a row of this width, or 0 without a text. A button
    // has a line of its own.
    Q_INVOKABLE double remarkHeight(const QString &text, bool hasButton, int indent,
                                    double width) const;

private:
    struct Line
    {
        int indent = 0;
        bool foldOnly = false;
        CodeWrap::Measured code;
        QString remark;
        bool replaced = false;
    };

    Line lineOf(const QAbstractItemModel &model, int row) const;
    const CodeWrap &wrap() const;

    QFont m_font;
    double m_lineHeight = 0;
    double m_padding = 0;
    double m_start = 0;
    double m_end = 0;
    double m_indent = 0;
    double m_indentShare = 1;
    double m_foldHeight = 0;
    QFont m_remarkFont;
    double m_remarkLine = 0;
    double m_remarkEnd = 0;
    double m_remarkPadding = 0;
    double m_remarkAbove = 0;
    double m_remarkBelow = 0;

    int m_spansRole = -1;
    int m_indentRole = -1;
    int m_remarkRole = -1;
    int m_replacedRole = -1;
    mutable std::optional<CodeWrap> m_wrap;
    QList<Line> m_lines;
};

} // namespace wakaba
