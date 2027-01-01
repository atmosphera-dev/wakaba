// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

.pragma library

const channels = ["r", "g", "b"]

// A channel (0 red, 1 green, 2 blue) as a whole number from 0 to 255.
function channelOf(color, channel) {
    return Math.round(color[channels[channel]] * 255)
}

// The same color with one channel changed. How see-through it is stays.
function withChannel(color, channel, value) {
    const parts = channels.map((name, i) => i === channel ? value / 255 : color[name])
    return Qt.rgba(parts[0], parts[1], parts[2], color.a)
}

// A number from 0 to 255 as the two digits it has in a # value.
function hexPair(value) {
    return value.toString(16).toUpperCase().padStart(2, "0")
}
