// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest

import "qrc:/qt/qml/Wakaba/Ui/Geometry.js" as Geometry
import "qrc:/qt/qml/Wakaba/Ui/Words.js" as Words

TestCase {
    name: "Words"

    Item {
        id: outer

        Item {
            Item {
                id: inner
            }
        }
    }

    function test_filled_data() {
        return [
            { tag: "in order", template: "%1 and %2", values: ["a", "b"], text: "a and b" },
            { tag: "again", template: "%2, %1, %2", values: ["a", "b"], text: "b, a, b" },
            // A handle can look like a place, too.
            { tag: "place in a value", template: "%1 %2", values: ["%2", "$&"], text: "%2 $&" },
            { tag: "no value", template: "%1 %2", values: ["a"], text: "a %2" }
        ]
    }
    function test_filled(data) {
        compare(Words.filled(data.template, data.values), data.text)
    }

    function test_filledBold() {
        compare(Words.filledBold("<%1> & more", ["a<img src=\"x\">&"]),
                "&lt;<b>a&lt;img src=&quot;x&quot;&gt;&amp;</b>&gt; &amp; more")
    }

    function test_listed_data() {
        return [
            { tag: "none", items: [], text: "" },
            { tag: "one", items: ["a"], text: "a" },
            { tag: "two", items: ["a", "b"], text: "a and b" },
            { tag: "three", items: ["a", "b", "c"], text: "a, b and c" },
            { tag: "too many", items: ["a", "b", "c", "d", "e"], text: "a, b, c and 2 more" }
        ]
    }
    function test_listed(data) {
        compare(Words.listed(data.items, 3), data.text)
    }

    function test_leafMargin() {
        verify(Geometry.leafMargin(300) < Geometry.leafMargin(700))
    }

    function test_isInside() {
        verify(Geometry.isInside(inner, outer))
        verify(Geometry.isInside(inner, inner))
        verify(!Geometry.isInside(outer, inner))
        verify(!Geometry.isInside(null, outer))
    }
}
