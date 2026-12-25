// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fakepages.h"

using namespace Qt::StringLiterals;

namespace wakaba {

QList<FakeElement> fakePage(const QString &name)
{
    if (name == u"volcanoes") {
        const QColor ink(0x25, 0x33, 0x46);
        return {
                {1, u"article"_s, {}, 16, ink},
                {2, u"header"_s, u"Fieldbook"_s, 23, ink},
                {3, u"h1"_s, u"How volcanoes form"_s, 48, QColor(0x26, 0x36, 0x53)},
                {4, u"p"_s,
                 u"Deep below our feet, rock can get hot enough to melt. "
                 "What happens when that melted rock finds a way to the surface?"_s,
                 18, ink},
                {5, u"svg"_s, {}, 16, ink},
                {6, u"h2"_s, u"From magma to lava"_s, 29, ink},
                {7, u"p"_s,
                 u"Below ground, melted rock is called magma. "
                 "When it flows out of a volcano, we call it lava."_s,
                 18, ink},
        };
    }
    if (name == u"night-sky") {
        const QColor ink(0xff, 0xf7, 0xdd);
        return {
                {1, u"article"_s, {}, 16, ink},
                {2, u"header"_s, u"Sky Club"_s, 23, ink},
                {3, u"h1"_s, u"Find the Big Dipper"_s, 48, QColor(0xff, 0xf0, 0xba)},
                {4, u"p"_s,
                 u"Look north for seven bright stars. "
                 "Four make a bowl and three make a handle."_s,
                 18, ink},
                {5, u"svg"_s, {}, 16, ink},
                {6, u"h2"_s, u"Follow the pointers"_s, 29, ink},
                {7, u"p"_s,
                 u"The two stars at the far end of the bowl point toward the North Star."_s, 18,
                 ink},
        };
    }
    return {};
}

} // namespace wakaba
