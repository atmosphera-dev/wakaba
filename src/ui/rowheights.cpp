// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "rowheights.h"

#include <algorithm>
#include <bit>

namespace wakaba {

double RowHeights::top(int row) const
{
    prepare();
    double sum = 0;
    for (int i = std::clamp(row, 0, count()); i > 0; i -= i & -i)
        sum += m_sums.at(i);
    return sum;
}

int RowHeights::rowAt(double place) const
{
    if (m_heights.isEmpty())
        return -1;
    prepare();
    int row = 0;
    double sum = 0;
    for (int step = int(std::bit_floor(unsigned(count()))); step > 0; step /= 2) {
        const int next = row + step;
        if (next <= count() && (sum + m_sums.at(next) <= place
                              || qFuzzyCompare(sum + m_sums.at(next), place))) {
            row = next;
            sum += m_sums.at(next);
        }
    }
    return std::min(row, count() - 1);
}

void RowHeights::reset(const QList<double> &heights)
{
    m_heights = heights;
    m_sums.clear();
}

void RowHeights::insert(int row, const QList<double> &heights)
{
    m_heights.insert(row, heights.size(), 0);
    std::copy(heights.cbegin(), heights.cend(), m_heights.begin() + row);
    m_sums.clear();
}

void RowHeights::remove(int row, int count)
{
    m_heights.remove(row, count);
    m_sums.clear();
}

void RowHeights::set(int row, double height)
{
    const double more = height - m_heights.at(row);
    m_heights[row] = height;
    if (more == 0 || m_sums.isEmpty())
        return;
    for (int i = row + 1; i < m_sums.size(); i += i & -i)
        m_sums[i] += more;
}

void RowHeights::prepare() const
{
    if (!m_sums.isEmpty())
        return;
    m_sums.resize(count() + 1);
    m_sums[0] = 0;
    for (int i = 1; i <= count(); ++i)
        m_sums[i] = m_heights.at(i - 1);
    for (int i = 1; i <= count(); ++i) {
        const int next = i + (i & -i);
        if (next <= count())
            m_sums[next] += m_sums.at(i);
    }
}

} // namespace wakaba
