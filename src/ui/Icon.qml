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
    // Official outline paths, without the invisible canvas. See LICENSES/Tabler-Icons.txt.
    readonly property var drawings: ({
        // Tabler 3.34.1: outline/info-circle
        about: "M3 12a9 9 0 1 0 18 0a9 9 0 0 0 -18 0M12 9h.01M11 12h1v4h1",
        // Tabler 3.34.1: outline/plus
        add: "M12 5l0 14M5 12l14 0",
        // Tabler 3.34.1: outline/alert-triangle
        alert: "M12 9v4"
             + "M10.363 3.591l-8.106 13.534a1.914 1.914 0 0 0 1.636 2.871h16.214a1.914 1.914 0 0 0 1.636 -2.87l-8.106 -13.536a1.914 1.914 0 0 0 -3.274 0z"
             + "M12 16h.01",
        // Tabler 3.34.1: outline/arrow-left
        back: "M5 12l14 0M5 12l6 6M5 12l6 -6",
        // Tabler 3.34.1: outline/book
        book: "M3 19a9 9 0 0 1 9 0a9 9 0 0 1 9 0M3 6a9 9 0 0 1 9 0a9 9 0 0 1 9 0M3 6l0 13M12 6l0 13"
            + "M21 6l0 13",
        // Tabler 3.34.1: outline/video
        camera: "M15 10l4.553 -2.276a1 1 0 0 1 1.447 .894v6.764a1 1 0 0 1 -1.447 .894l-4.553 -2.276v-4z"
              + "M3 6m0 2a2 2 0 0 1 2 -2h8a2 2 0 0 1 2 2v8a2 2 0 0 1 -2 2h-8a2 2 0 0 1 -2 -2z",
        // Tabler 3.34.1: outline/check
        check: "M5 12l5 5l10 -10",
        // Tabler 3.34.1: outline/x
        close: "M18 6l-12 12M6 6l12 12",
        // Tabler 3.34.1: outline/code
        code: "M7 8l-4 4l4 4M17 8l4 4l-4 4M14 4l-4 16",
        // Tabler 3.34.1: outline/copy
        copy: "M7 7m0 2.667a2.667 2.667 0 0 1 2.667 -2.667h8.666a2.667 2.667 0 0 1 2.667 2.667v8.666a2.667 2.667 0 0 1 -2.667 2.667h-8.666a2.667 2.667 0 0 1 -2.667 -2.667z"
            + "M4.012 16.737a2.005 2.005 0 0 1 -1.012 -1.737v-10c0 -1.1 .9 -2 2 -2h10c.75 0 1.158 .385 1.5 1",
        // Tabler 3.34.1: outline/device-floppy
        disk: "M6 4h10l4 4v10a2 2 0 0 1 -2 2h-12a2 2 0 0 1 -2 -2v-12a2 2 0 0 1 2 -2"
            + "M12 14m-2 0a2 2 0 1 0 4 0a2 2 0 1 0 -4 0M14 4l0 4l-6 0l0 -4",
        // Tabler 3.34.1: outline/chevron-down
        down: "M6 9l6 6l6 -6",
        // Tabler 3.34.1: outline/download
        download: "M4 17v2a2 2 0 0 0 2 2h12a2 2 0 0 0 2 -2v-2M7 11l5 5l5 -5M12 4l0 12",
        // Tabler 3.34.1: outline/logout
        exit: "M14 8v-2a2 2 0 0 0 -2 -2h-7a2 2 0 0 0 -2 2v12a2 2 0 0 0 2 2h7a2 2 0 0 0 2 -2v-2"
            + "M9 12h12l-3 -3M18 15l3 -3",
        // Tabler 3.34.1: outline/eye
        eye: "M10 12a2 2 0 1 0 4 0a2 2 0 0 0 -4 0"
           + "M21 12c-2.4 4 -5.4 6 -9 6c-3.6 0 -6.6 -2 -9 -6c2.4 -4 5.4 -6 9 -6c3.6 0 6.6 2 9 6",
        // Tabler 3.34.1: outline/search
        find: "M10 10m-7 0a7 7 0 1 0 14 0a7 7 0 1 0 -14 0M21 21l-6 -6",
        // Tabler 3.34.1: outline/trash
        forget: "M4 7l16 0M10 11l0 6M14 11l0 6M5 7l1 12a2 2 0 0 0 2 2h8a2 2 0 0 0 2 -2l1 -12"
              + "M9 7v-3a1 1 0 0 1 1 -1h4a1 1 0 0 1 1 1v3",
        // Tabler 3.34.1: outline/arrow-right
        forward: "M5 12l14 0M13 18l6 -6M13 6l6 6",
        // Tabler 3.34.1: outline/world
        globe: "M3 12a9 9 0 1 0 18 0a9 9 0 0 0 -18 0M3.6 9h16.8M3.6 15h16.8M11.5 3a17 17 0 0 0 0 18"
             + "M12.5 3a17 17 0 0 1 0 18",
        // Tabler 3.34.1: outline/clock
        guest: "M3 12a9 9 0 1 0 18 0a9 9 0 0 0 -18 0M12 7v5l3 3",
        // Tabler 3.34.1: outline/home
        home: "M5 12l-2 0l9 -9l9 9l-2 0M5 12v7a2 2 0 0 0 2 2h10a2 2 0 0 0 2 -2v-7"
            + "M9 21v-6a2 2 0 0 1 2 -2h2a2 2 0 0 1 2 2v6",
        // Tabler 3.34.1: outline/link
        link: "M9 15l6 -6M11 6l.463 -.536a5 5 0 0 1 7.071 7.072l-.534 .464"
            + "M13 18l-.397 .534a5.068 5.068 0 0 1 -7.127 0a4.972 4.972 0 0 1 0 -7.071l.524 -.463",
        // Tabler 3.34.1: outline/loader-2
        loading: "M12 3a9 9 0 1 0 9 9",
        // Tabler 3.34.1: outline/lock
        lock: "M5 13a2 2 0 0 1 2 -2h10a2 2 0 0 1 2 2v6a2 2 0 0 1 -2 2h-10a2 2 0 0 1 -2 -2v-6z"
            + "M11 16a1 1 0 1 0 2 0a1 1 0 0 0 -2 0M8 11v-4a4 4 0 1 1 8 0v4",
        // Tabler 3.34.1: outline/menu-2
        menu: "M4 6l16 0M4 12l16 0M4 18l16 0",
        // Tabler 3.34.1: outline/microphone
        microphone: "M9 2m0 3a3 3 0 0 1 3 -3h0a3 3 0 0 1 3 3v5a3 3 0 0 1 -3 3h0a3 3 0 0 1 -3 -3z"
                  + "M5 10a7 7 0 0 0 14 0M8 21l8 0M12 17l0 4",
        // Tabler 3.34.1: outline/minus
        minus: "M5 12l14 0",
        // Tabler 3.34.1: outline/moon
        moon: "M12 3c.132 0 .263 0 .393 0a7.5 7.5 0 0 0 7.92 12.446a9 9 0 1 1 -8.313 -12.454z",
        // Tabler 3.34.1: outline/mountain
        mountain: "M3 20h18l-6.921 -14.612a2.3 2.3 0 0 0 -4.158 0l-6.921 14.612z"
                + "M7.5 11l2 2.5l2.5 -2.5l2 3l2.5 -2",
        // Tabler 3.34.1: outline/palette
        palette: "M12 21a9 9 0 0 1 0 -18c4.97 0 9 3.582 9 8c0 1.06 -.474 2.078 -1.318 2.828c-.844 .75 -1.989 1.172 -3.182 1.172h-2.5a2 2 0 0 0 -1 3.75a1.3 1.3 0 0 1 -1 2.25"
               + "M8.5 10.5m-1 0a1 1 0 1 0 2 0a1 1 0 1 0 -2 0"
               + "M12.5 7.5m-1 0a1 1 0 1 0 2 0a1 1 0 1 0 -2 0"
               + "M16.5 10.5m-1 0a1 1 0 1 0 2 0a1 1 0 1 0 -2 0",
        // Tabler 3.34.1: outline/clipboard
        paste: "M9 5h-2a2 2 0 0 0 -2 2v12a2 2 0 0 0 2 2h10a2 2 0 0 0 2 -2v-12a2 2 0 0 0 -2 -2h-2"
             + "M9 3m0 2a2 2 0 0 1 2 -2h2a2 2 0 0 1 2 2v0a2 2 0 0 1 -2 2h-2a2 2 0 0 1 -2 -2z",
        // Tabler 3.34.1: outline/pencil
        pencil: "M4 20h4l10.5 -10.5a2.828 2.828 0 1 0 -4 -4l-10.5 10.5v4M13.5 6.5l4 4",
        // Tabler 3.34.1: outline/photo
        picture: "M15 8h.01"
               + "M3 6a3 3 0 0 1 3 -3h12a3 3 0 0 1 3 3v12a3 3 0 0 1 -3 3h-12a3 3 0 0 1 -3 -3v-12z"
               + "M3 16l5 -5c.928 -.893 2.072 -.893 3 0l5 5M14 14l1 -1c.928 -.893 2.072 -.893 3 0l3 3",
        // Tabler 3.34.1: outline/box-multiple
        popup: "M7 3m0 2a2 2 0 0 1 2 -2h10a2 2 0 0 1 2 2v10a2 2 0 0 1 -2 2h-10a2 2 0 0 1 -2 -2z"
             + "M17 17v2a2 2 0 0 1 -2 2h-10a2 2 0 0 1 -2 -2v-10a2 2 0 0 1 2 -2h2",
        // Tabler 3.34.1: outline/user
        profile: "M8 7a4 4 0 1 0 8 0a4 4 0 0 0 -8 0M6 21v-2a4 4 0 0 1 4 -4h4a4 4 0 0 1 4 4v2",
        // Tabler 3.34.1: outline/help-circle
        question: "M3 12a9 9 0 1 0 18 0a9 9 0 0 0 -18 0M12 16v.01"
                + "M12 13a2 2 0 0 0 .914 -3.782a1.98 1.98 0 0 0 -2.414 .483",
        // Tabler 3.34.1: outline/power
        quit: "M7 6a7.75 7.75 0 1 0 10 0M12 4l0 8",
        // Tabler 3.34.1: outline/history
        records: "M12 8l0 4l2 2M3.05 11a9 9 0 1 1 .5 4m-.5 5v-5h5",
        // Tabler 3.34.1: outline/reload
        reload: "M19.933 13.041a8 8 0 1 1 -9.925 -8.788c3.899 -1 7.935 1.007 9.425 4.747M20 4v5h-5",
        // Tabler 3.34.1: outline/route
        route: "M3 19a2 2 0 1 0 4 0a2 2 0 0 0 -4 0M19 7a2 2 0 1 0 0 -4a2 2 0 0 0 0 4z"
             + "M11 19h5.5a3.5 3.5 0 0 0 0 -7h-8a3.5 3.5 0 0 1 0 -7h4.5",
        // Tabler 3.34.1: outline/settings
        settings: "M10.325 4.317c.426 -1.756 2.924 -1.756 3.35 0a1.724 1.724 0 0 0 2.573 1.066c1.543 -.94 3.31 .826 2.37 2.37a1.724 1.724 0 0 0 1.065 2.572c1.756 .426 1.756 2.924 0 3.35a1.724 1.724 0 0 0 -1.066 2.573c.94 1.543 -.826 3.31 -2.37 2.37a1.724 1.724 0 0 0 -2.572 1.065c-.426 1.756 -2.924 1.756 -3.35 0a1.724 1.724 0 0 0 -2.573 -1.066c-1.543 .94 -3.31 -.826 -2.37 -2.37a1.724 1.724 0 0 0 -1.065 -2.572c-1.756 -.426 -1.756 -2.924 0 -3.35a1.724 1.724 0 0 0 1.066 -2.573c-.94 -1.543 .826 -3.31 2.37 -2.37c1 .608 2.296 .07 2.572 -1.065z"
                + "M9 12a3 3 0 1 0 6 0a3 3 0 0 0 -6 0",
        // Tabler 3.34.1: outline/arrow-back-up
        undo: "M9 14l-4 -4l4 -4M5 10h11a4 4 0 1 1 0 8h-1",
        // Tabler 3.34.1: outline/lock-open
        unlock: "M5 11m0 2a2 2 0 0 1 2 -2h10a2 2 0 0 1 2 2v6a2 2 0 0 1 -2 2h-10a2 2 0 0 1 -2 -2z"
              + "M12 16m-1 0a1 1 0 1 0 2 0a1 1 0 1 0 -2 0M8 11v-5a4 4 0 0 1 8 0",
        // Tabler 3.34.1: outline/chevron-up
        up: "M6 15l6 -6l6 6",
        // Tabler 3.34.1: outline/app-window
        window: "M3 5m0 2a2 2 0 0 1 2 -2h14a2 2 0 0 1 2 2v10a2 2 0 0 1 -2 2h-14a2 2 0 0 1 -2 -2z"
              + "M6 8h.01M9 8h.01"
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
            strokeWidth: 2
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin

            PathSvg { path: icon.drawings[icon.name] ?? "" }
        }
    }
}
