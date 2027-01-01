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
    // As in the code, for example href="...".
    QString attributes = {};
};

// The elements of a page in the approved look, the article first. The name is
// volcanoes, night-sky, or one of Wakaba's own: not-an-address, no-such-place and
// stopped. Any other page is empty.
QList<FakeElement> fakePage(const QString &name);

} // namespace wakaba
