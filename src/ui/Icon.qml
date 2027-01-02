// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Shapes

// A line drawing, by name, centered in the item. An unknown name shows nothing.
Item {
    id: icon

    required property string name
    property color color: Theme.ink
    property real size: Theme.icon

    readonly property real grid: 24
    readonly property var drawings: ({
        about: "M21 12A9 9 0 1 1 3 12A9 9 0 1 1 21 12M12 11V17M12 7V7.1",
        add: "M12 5V19M5 12H19",
        alert: "M12 3L22 21H2ZM12 10V14M12 17V17.3",
        back: "M20 12H4M11 5L4 12L11 19",
        book: "M2 5Q7 3 12 6Q17 3 22 5V20Q17 18 12 21Q7 18 2 20ZM12 6V21",
        check: "M4 12L10 18L21 6",
        close: "M6 6L18 18M6 18L18 6",
        camera: "M3 6H15V18H3ZM15 10L21 6V18L15 14",
        code: "M7 6L1 12L7 18M17 6L23 12L17 18M14 3L10 21",
        copy: "M9 9H21V21H9ZM5 15H3V3H15V5",
        disk: "M3 3H16L21 8V21H3ZM8 3V9H15V3M8 21V14H16V21",
        exit: "M11 3H3V21H11M9 12H22M17 7L22 12L17 17",
        window: "M3 4H21V20H3ZM3 9H21",
        download: "M12 2V16M6 10L12 16L18 10M3 16V21H21V16",
        down: "M6 9L12 15L18 9",
        eye: "M2 12Q12 -3 22 12Q12 27 2 12ZM15 12A3 3 0 1 1 9 12A3 3 0 1 1 15 12",
        forward: "M4 12H20M13 5L20 12L13 19",
        globe: "M21 12A9 9 0 1 1 3 12A9 9 0 1 1 21 12M3 12H21M12 3Q3 12 12 21Q21 12 12 3",
        forget: "M3 6H21M9 6V3H15V6M5 6L6 21H18L19 6M10 10V17M14 10V17",
        guest: "M21 12A9 9 0 1 1 3 12A9 9 0 1 1 21 12M12 7V12L16 14",
        link: "M10 14A4.5 4.5 0 0 0 16.5 14L20 10.5A4.5 4.5 0 0 0 13.5 4L12 5.5"
              + "M14 10A4.5 4.5 0 0 0 7.5 10L4 13.5A4.5 4.5 0 0 0 10.5 20L12 18.5",
        loading: "M12 3A9 9 0 1 1 3 12",
        lock: "M4 10H20V22H4ZM7 10V7A5 5 0 0 1 17 7V10M12 14V18",
        menu: "M3 6H21M3 12H21M3 18H21",
        microphone: "M9 5A3 3 0 0 1 15 5V11A3 3 0 0 1 9 11ZM5 10V11A7 7 0 0 0 19 11V10M12 18V22M9 22H15",
        moon: "M14 3A9 9 0 1 0 21 15Q11 16 14 3Z",
        mountain: "M2 20L9 7H15L22 20ZM8 11L12 14L16 11",
        noProfile: "M3 3L21 21M3 9V20H14M8 4H16L21 9V15M10 4V8H15V4",
        palette: "M12 3C0 3 0 21 12 21C18 21 10 14 17 14C25 14 21 3 12 3ZM7 11H7.5M11 7H11.5M16 8H16.5M8 16H8.5",
        paste: "M8 4H5V21H19V4H16M8 2H16V7H8Z",
        pencil: "M4 16L17 3L21 7L8 20L3 21ZM14 6L18 10",
        picture: "M3 3H21V21H3ZM3 17L10 10L16 16L19 13L21 15M17 8A2 2 0 1 1 13 8A2 2 0 1 1 17 8",
        popup: "M9 8H3V21H16V15M9 3H21V13H9Z",
        profile: "M16 8A4 4 0 1 1 8 8A4 4 0 1 1 16 8M4 21Q4 14 12 14Q20 14 20 21",
        question: "M21 12A9 9 0 1 1 3 12A9 9 0 1 1 21 12M9 9.5A3 3 0 1 1 12 13V14M12 17V17.1",
        quit: "M14 3H4V21H14M9 12H21M16 7L21 12L16 17",
        records: "M3 5H21V20H3ZM3 10H21M8 15H12",
        reload: "M20 10A8.3 8.3 0 1 0 20 15M20 4V10H14",
        // Tabler Icons 3.34.1, outline/route (MIT)
        route: "M3 19a2 2 0 1 0 4 0a2 2 0 0 0 -4 0M19 7a2 2 0 1 0 0 -4a2 2 0 0 0 0 4z"
               + "M11 19h5.5a3.5 3.5 0 0 0 0 -7h-8a3.5 3.5 0 0 1 0 -7h4.5",
        settings: "M3 7H8M12 7H21M3 17H12M16 17H21M12 7A2 2 0 1 1 8 7A2 2 0 1 1 12 7"
                  + "M16 17A2 2 0 1 1 12 17A2 2 0 1 1 16 17",
        star: "M12 2L15 9L22 10L17 15L18 22L12 18L6 22L7 15L2 10L9 9Z",
        undo: "M9 4L3 10L9 16M3 10H15Q21 10 21 16V20",
        unlock: "M2 11H15V22H2ZM11 11V7A5 5 0 0 1 21 7V9M8 15V18",
        up: "M6 15L12 9L18 15"
    })

    implicitWidth: size
    implicitHeight: size
    Accessible.ignored: true

    Shape {
        anchors.centerIn: parent
        anchors.alignWhenCentered: false
        width: icon.grid
        height: icon.grid
        scale: icon.size / icon.grid
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeColor: icon.color
            strokeWidth: 1.9
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin

            PathSvg { path: icon.drawings[icon.name] ?? "" }
        }
    }
}
