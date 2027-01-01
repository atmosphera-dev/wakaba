// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

import "Colors.js" as Colors

// One of the three parts of a color. The track shows what the color becomes when
// only this part changes; the number and its two digits in the # value are beside
// it.
RowLayout {
    id: row

    // 0 is red, 1 green and 2 blue.
    required property int channel
    required property string name
    property color color

    signal moved(color color)

    readonly property int amount: Colors.channelOf(color, channel)
    // Only what it looks like: a see-through track would be hard to read.
    readonly property color opaque: Qt.rgba(color.r, color.g, color.b, 1)

    function focusSlider(reason: int) {
        slider.forceActiveFocus(reason)
        // Also when it already had the focus for another reason.
        slider.focusReason = reason
    }

    spacing: 12

    UiText {
        text: row.name
        font: Theme.noticeFont
        color: Theme.sourceInk
        Layout.preferredWidth: 48
        Accessible.ignored: true
    }
    T.Slider {
        id: slider

        from: 0
        to: 255
        stepSize: 1
        snapMode: T.Slider.SnapAlways
        value: row.amount
        implicitHeight: 24
        focusPolicy: Qt.StrongFocus
        activeFocusOnTab: true
        Layout.fillWidth: true
        Accessible.name: row.name
        onMoved: row.moved(Colors.withChannel(row.color, row.channel, Math.round(value)))
        Keys.onPressed: (event) => {
            const step = event.key === Qt.Key_PageUp ? 16 : event.key === Qt.Key_PageDown ? -16 : 0
            if (step === 0)
                return
            row.moved(Colors.withChannel(row.color, row.channel,
                                         Math.max(0, Math.min(255, row.amount + step))))
            event.accepted = true
        }

        background: Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: slider.width
            height: 14
            radius: 7
            border.width: 1
            border.color: Theme.trackBorder
            gradient: Gradient {
                orientation: Gradient.Horizontal

                GradientStop {
                    position: 0
                    color: Colors.withChannel(row.opaque, row.channel, 0)
                }
                GradientStop {
                    position: 1
                    color: Colors.withChannel(row.opaque, row.channel, 255)
                }
            }
        }
        handle: Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            x: slider.visualPosition * (slider.width - width)
            width: 20
            height: 20
            radius: 10
            color: Theme.sliderHandle
            border.width: 2
            border.color: Theme.sliderHandleBorder

            FocusRing {
                around: 10
                visible: slider.visualFocus
            }
        }
    }
    UiText {
        text: row.amount
        font: Theme.mixerNumberFont
        color: Theme.sourceInk
        horizontalAlignment: Text.AlignRight
        Layout.preferredWidth: 34
        Accessible.ignored: true
    }
    UiText {
        text: Colors.hexPair(row.amount)
        font: Theme.mixerNumberFont
        color: Theme.changed
        horizontalAlignment: Text.AlignRight
        Layout.preferredWidth: 22
        Accessible.ignored: true
    }
}
