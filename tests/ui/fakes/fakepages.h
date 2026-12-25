// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QColor>
#include <QList>
#include <QString>

namespace wakaba {

struct FakeElement
{
    int nodeId = 0;
    QString tag;
    // Empty for the article, which holds the others, and for the picture.
    QString text;
    double fontSize = 0;
    QColor color;
};

// The elements of a page in the approved look, the article first. The name is
// volcanoes or night-sky; any other page is empty.
QList<FakeElement> fakePage(const QString &name);

} // namespace wakaba
