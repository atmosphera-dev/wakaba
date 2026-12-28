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
    // The height of a row that is only a fold.
    Q_PROPERTY(double foldHeight MEMBER m_foldHeight NOTIFY changed)

public:
    using RowMeasure::RowMeasure;

    void setFont(const QFont &font);

    void reset(const QAbstractItemModel *model) override;
    void insert(const QAbstractItemModel &model, int row, int count) override;
    void remove(int row, int count) override;
    void update(const QAbstractItemModel &model, int row, int count) override;
    double height(int row, double width) const override;

private:
    struct Line
    {
        int indent = 0;
        bool foldOnly = false;
        CodeWrap::Measured code;
    };

    Line lineOf(const QAbstractItemModel &model, int row) const;
    const CodeWrap &wrap() const;

    QFont m_font;
    double m_lineHeight = 0;
    double m_padding = 0;
    double m_start = 0;
    double m_end = 0;
    double m_indent = 0;
    double m_foldHeight = 0;

    int m_spansRole = -1;
    int m_indentRole = -1;
    mutable std::optional<CodeWrap> m_wrap;
    QList<Line> m_lines;
};

} // namespace wakaba
