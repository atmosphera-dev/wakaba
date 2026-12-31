// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <chrono>

// How pointing with the mouse is judged, on the page and in its source. To be tuned by
// hand; everything about it is here. Lengths are in pixels, angles in degrees.
namespace wakaba::pointing {

using std::chrono::milliseconds;

// Something else is highlighted once the pointer has stayed on it for this long.
constexpr milliseconds settleAfter{300};

// The corridor along the line between an element and its source.
// How far it reaches to each side of the line at the element. It gets wider toward the
// source, until it takes in all the lines that are lit there.
constexpr double corridorAtElement = 40;
// How far it reaches past the first and the last of these lines.
constexpr double corridorPastSource = 6;
// Whoever rests there for this long means what is under the pointer.
constexpr milliseconds corridorRest{500};

// Outside of the corridor, a pointer is on its way as long as it moves toward something.
// One that did not move for this long rests.
constexpr milliseconds restAfter{150};
// Once a pointer has come this part of the way from the element to the CSS part, it hardly means
// anything else, and may stop for longer. Before that it can as well be on its way to
// something close by, which should be pointed at without waiting.
constexpr double partToStyles = 0.25;
constexpr milliseconds stylesRest{1500};
// A resting hand moves the pointer by less than this.
constexpr double restingHand = 6;
// The last part of a rest is for movements that are already waiting because the program was
// busy. While even this part ends that much too late, they get it again.
constexpr milliseconds catchUp{50};
// But a pointer that did not move for this long rests in any case.
constexpr milliseconds restAtLast{1000};
// The direction is taken over this time, so that a shaking hand doesn't matter.
constexpr milliseconds directionOver{80};
// A shorter way than this has no direction yet. Then it is taken over more time, as far as
// the places are remembered.
constexpr double shortestWay = 3;
constexpr milliseconds remembered{300};
// How far beside the CSS part still counts.
constexpr double widening = 8;
// The same between the element and its source. It is more, because a hand moves in a bow, and
// can leave the element at any side before it gets to the corridor.
constexpr double wideningAcross = 30;
// How much of the upper side of the CSS part counts for a pointer that comes from the page:
// the part where the numbers and buttons are.
constexpr double upperSide = 0.5;

} // namespace wakaba::pointing
