// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import Wakaba.Fakes
import Wakaba.Ui

TestCase {
    name: "MatchedRows"

    FakeSourceModel {
        id: source
    }
    MatchedRows {
        id: rows

        model: source
    }
    SignalSpy {
        id: changes

        target: rows
        signalName: "rowsChanged"
    }

    function init() {
        source.page = ""
        source.page = "volcanoes"
        rows.nodeId = 0
        changes.clear()
    }

    function test_node() {
        compare([rows.first, rows.last], [-1, -1])
        rows.nodeId = 3
        compare([rows.first, rows.last, rows.indent], [2, 2, 1])
        verify(rows.contains(2))
        verify(!rows.contains(1))
        compare(changes.count, 1)
        rows.nodeId = 1
        compare([rows.first, rows.last, rows.indent], [0, 7, 0])
        rows.nodeId = 999
        compare([rows.first, rows.last], [-1, -1])
        verify(!rows.contains(-1))
    }

    function test_followsTheModel() {
        rows.nodeId = 6
        compare(rows.first, 5)
        source.toggleFold(5)
        compare(rows.first, 8)
        source.toggleFold(5)
        compare(rows.first, 5)
        source.page = "night-sky"
        compare(rows.first, 5)
        source.page = ""
        compare(rows.first, -1)
    }

    function test_growingNode() {
        rows.nodeId = 5
        compare([rows.first, rows.last], [4, 4])
        source.toggleFold(5)
        compare([rows.first, rows.last], [4, 7])
    }

    Component {
        id: temporary

        FakeSourceModel {
            page: "volcanoes"
        }
    }

    function test_modelGoesAway() {
        const model = temporary.createObject(this)
        rows.model = model
        rows.nodeId = 3
        compare(rows.first, 2)
        model.destroy()
        tryCompare(rows, "first", -1)
        rows.model = source
        compare(rows.first, 2)
    }
}
