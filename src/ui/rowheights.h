// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QList>

namespace wakaba {

// The heights of rows that lie one under the other, and where each of them starts. Finding a
// row or changing one height takes a few steps, however many rows there are.
class RowHeights
{
public:
    int count() const { return int(m_heights.size()); }
    double height(int row) const { return m_heights.value(row); }
    // The upper edge of a row, counted from the first one. The row after the last starts where
    // that one ends.
    double top(int row) const;
    double total() const { return top(count()); }
    // The row at this place, or the closest one. -1 without rows.
    int rowAt(double place) const;

    void reset(const QList<double> &heights);
    void insert(int row, const QList<double> &heights);
    void remove(int row, int count);
    void set(int row, double height);

private:
    void prepare() const;

    QList<double> m_heights;
    // Sums of runs of heights (a Fenwick tree), made when they are needed. The one at i is of
    // as many heights before i as the lowest bit of i says.
    mutable QList<double> m_sums;
};

} // namespace wakaba
