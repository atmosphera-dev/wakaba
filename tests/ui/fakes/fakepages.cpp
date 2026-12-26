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
    const QColor ink(0x25, 0x33, 0x46);
    const QColor heading(0x26, 0x36, 0x53);
    const FakeElement article{1, u"article"_s, {}, 18, ink};
    const FakeElement header{2, u"header"_s, u"Wakaba"_s, 23, ink};
    if (name == u"not-an-address") {
        return {
                article,
                header,
                {3, u"h1"_s, u"That is not an address"_s, 48, heading},
                {4, u"p"_s, u"An address tells Wakaba where to go. Here is one:"_s, 18, ink},
                {5, u"code"_s, u"https://fieldbook.example/earth/volcanoes"_s, 19,
                 QColor(0x11, 0x55, 0x3f)},
                {6, u"p"_s,
                 u"fieldbook.example names the site. The part after it, /earth/volcanoes, "
                 "tells the site which page you want."_s,
                 18, ink},
                {7, u"p"_s, u"What you typed stayed here. Edit it in the address bar."_s, 18, ink},
        };
    }
    if (name == u"no-such-place") {
        return {
                article,
                header,
                {3, u"h1"_s, u"No such place"_s, 48, heading},
                {4, u"p"_s, u"Wakaba could not find a computer named volcanos.exampel."_s, 18, ink},
                {5, u"p"_s,
                 u"Check the spelling in the address bar and press Enter to try again."_s, 18, ink},
        };
    }
    if (name == u"stopped") {
        return {
                article,
                header,
                {3, u"h1"_s, u"This page stopped working"_s, 48, heading},
                {4, u"p"_s, u"Reload to ask the site for a fresh copy."_s, 18, ink},
                {5, u"a"_s, u"Reload"_s, 16, QColor(Qt::white),
                 u"href=\"https://fieldbook.example/earth/volcanoes\""_s},
        };
    }
    return {};
}

} // namespace wakaba
