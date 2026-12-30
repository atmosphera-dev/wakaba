// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

pragma Singleton

import QtQuick

// Every color, size and font of the look. Sizes are in logical pixels.
QtObject {
    id: theme

    // The kinds of window, in the order of wakaba::WindowKind.
    enum WindowKind {
        Profiles,
        Guest,
        NoProfile
    }

    function defaultIcon(kind: int): string {
        return kind === Theme.WindowKind.Guest ? "waving-hand"
             : kind === Theme.WindowKind.NoProfile ? "rainbow" : "open-book"
    }
    function baseColor(kind: int): color {
        return ProfileIcons.base(defaultIcon(kind))
    }
    function profileImage(id: string, fallback: url, pixels: int): url {
        const picture = ProfileIcons.picture(id, pixels)
        return String(picture) ? picture : fallback
    }
    function deepColor(kind: int): color {
        return ProfileIcons.deep(defaultIcon(kind))
    }

    // Window
    readonly property color ink: "#152f2b"
    readonly property color dimInk: "#69757b"
    readonly property color line: "#c9d3c9"
    readonly property color onDeep: "white"
    readonly property color activeTab: "white"
    readonly property color activeTabInk: "#144b3c"
    readonly property color activeTabShadow: "#17372f"
    readonly property real activeTabShadowOpacity: 0.15
    readonly property color addressRow: "white"
    readonly property color addressField: "#f3f6f3"
    readonly property color addressFieldBorder: "#b3c3bb"
    readonly property color addressHint: "#475750"
    readonly property color passwordField: "white"
    readonly property color card: "white"
    readonly property color cardBorder: "#97b2a6"
    readonly property color cardShadow: "#17372f"
    // Lies over a page that stands still.
    readonly property color veil: "#66152f2b"
    readonly property color menuCurrent: "#e0ece8"
    readonly property color info: "#cedff9"
    readonly property color field: "white"
    readonly property color fieldBorder: "#94a79d"
    readonly property color progressTrack: "#e5e5e5"
    readonly property color progressBorder: "#adadad"
    readonly property color notice: "#fff2cd"
    readonly property color danger: "#8a311d"
    readonly property color focus: "#215bdf"
    readonly property color focusGap: "white"

    // Book
    readonly property color pageLabel: "#ffeb99"
    readonly property color sourceLabel: "#adedd0"
    readonly property color labelInk: "#19372b"
    // The switch between the two sides, on either of the two colors above.
    readonly property color sideSwitch: "#66ffffff"
    readonly property color sideShown: "white"
    readonly property color spinePage: "#ffda40"
    readonly property color spineSource: "#34a86e"
    readonly property color spineGrip: "#1a503b"
    readonly property color emptyPage: "white"
    readonly property color outline: "#126746"
    readonly property color outlineOnDark: "#ffdc49"

    // Leaves with something of Wakaba's own
    readonly property color leafPage: "#f4fbff"
    readonly property color sky: "#a5e1ff"
    readonly property color blue: "#075883"
    readonly property color noteInk: "#38576a"
    readonly property int sheetWidth: 780
    readonly property color quietButton: "white"
    readonly property color quietButtonBorder: "#91b5c9"
    readonly property color current: "#d7f1ff"
    readonly property color choiceBorder: "#547468"

    // Source
    readonly property color source: "#f4fbf5"
    readonly property color sourceInk: "#203832"
    readonly property color tag: "#086453"
    readonly property color attribute: "#964306"
    readonly property color match: "#c0f3d1"
    readonly property color glimpse: "#154e40"
    readonly property color matchInk: "#143829"
    readonly property color matchTag: "#08543d"
    readonly property color matchAttribute: "#893500"
    readonly property color fold: "#e0ece8"
    readonly property color foldInk: "#204f43"
    readonly property color stylesLine: "#97b2a6"
    readonly property color stylesHeading: "#436056"
    readonly property color changed: "#893500"
    readonly property color editField: "white"
    readonly property color editSelection: "#b9d3ff"
    readonly property color undo: "#10553c"
    readonly property color swatchBorder: "#384f47"
    readonly property color swatchSquare: "#a9b9b2"
    readonly property color mixer: "white"
    readonly property color trackBorder: "#657970"
    readonly property color sliderHandle: "white"
    readonly property color sliderHandleBorder: "#17372f"
    readonly property color scrollHandle: "#8aa59a"

    // Sizes
    readonly property int control: 36
    readonly property int controlRadius: 8
    readonly property int controlPadding: 8
    readonly property int controlGap: 7
    readonly property int controlLine: 18
    readonly property real controlLeading: 0.5
    readonly property int icon: 20
    // Below this width buttons say less.
    readonly property int narrowWindow: 960
    readonly property int profileColumn: 68
    readonly property int profileTile: 54
    readonly property int profileTileRadius: 12
    readonly property real lockedPictureOpacity: 0.58
    readonly property real lockOpacity: 0.5
    readonly property int profilePicture: 42
    readonly property int profilePictureRadius: 9
    readonly property int tab: 184
    // Leaves room for about six letters of the title.
    readonly property int tabNarrow: 150
    readonly property int tabRadius: 9
    readonly property int tabIcon: 17
    readonly property int tabCloseIcon: 16
    readonly property int addressHeight: 38
    readonly property int form: 395
    readonly property int cardWidth: 440
    readonly property int cardRadius: 12
    readonly property int cardPadding: 20
    readonly property int cardMargin: 24
    readonly property int menuWidth: 250
    readonly property int formControl: 48
    readonly property int paneLabel: 45
    readonly property int panePadding: 18
    readonly property int paneMinimum: 220
    // Below these widths the heading of the source says less.
    readonly property int sourceSmall: 560
    readonly property int sourceNarrow: 475
    readonly property int sourceNarrower: 305
    // How wide the book has to be to show both sides. Then the page has as much as a phone, which
    // sites are made for, and the source has more than sourceTagsBelow, so it starts with lines.
    readonly property int bothSidesFrom: 700
    // Beside a page, the source gets at least this share, and below this width only its tags.
    readonly property real sourceShare: 0.1
    readonly property int sourceTagsBelow: 260
    // The part of a line's width that indents can take.
    readonly property real indentShare: 0.4
    // The page's share at the start, and when somebody goes back to it.
    readonly property real pageShare: 0.6
    readonly property int spine: 10
    readonly property int outlineGap: 7
    readonly property int outlineWidth: 2
    readonly property int joinWidth: 3
    readonly property int joinRim: 5
    readonly property real joinDot: 4.5
    readonly property int matchRadius: 8
    readonly property int sourceIndent: 18
    readonly property real codeLine: 27.71
    // Room above the letters of a line.
    readonly property real codeLeading: 2.3
    readonly property int foldLine: 21
    readonly property int emptyTitleLine: 49
    readonly property real emptyTextLine: 28.5
    readonly property real emptyTextLeading: 1.3
    readonly property int swatch: 13
    readonly property int leafMargin: 34
    readonly property int recordDate: 115
    readonly property int setupMargin: 54
    readonly property int setupColumn: 480
    // Lines of headings and paragraphs. Paragraphs take a whole number of pixels, so
    // that rounding doesn't add up over a leaf.
    readonly property int leafTitleLine: 42
    readonly property int setupTitleLine: 40
    readonly property int sectionLine: 30
    readonly property real leafLine: 25.16
    readonly property real leafLeading: 1.5
    readonly property real leafNoteLine: 22.2

    // Fonts. The files list exactly the weights used here.
    readonly property FontLoader sansFile: FontLoader { source: "fonts/WakabaSans.ttf" }
    readonly property FontLoader serifFile: FontLoader { source: "fonts/WakabaSerif.ttf" }
    readonly property FontLoader monoFile: FontLoader { source: "fonts/WakabaMono.ttf" }

    function sans(size: real, weight: int, spacing: real): font {
        return Qt.font({ family: theme.sansFile.name, pixelSize: size, weight: weight,
                         letterSpacing: spacing })
    }
    function serif(size: real, weight: int, spacing: real): font {
        return Qt.font({ family: theme.serifFile.name, pixelSize: size, weight: weight,
                         letterSpacing: spacing })
    }
    // Full hinting makes every letter a whole number of pixels wide.
    function mono(size: real, weight: int): font {
        return Qt.font({ family: theme.monoFile.name, pixelSize: size, weight: weight,
                         hintingPreference: Font.PreferFullHinting })
    }

    readonly property font bodyFont: sans(16, 400, 0)
    readonly property font brandFont: sans(21, 700, -0.8)
    readonly property font controlFont: sans(14, 650, 0)
    readonly property font columnHeadingFont: sans(13, 700, 0)
    readonly property font profileFont: sans(16, 650, 0)
    readonly property font profileStateFont: sans(13, 550, 0)
    readonly property font addressFont: sans(15, 400, 0)
    readonly property font fieldLabelFont: sans(16, 700, 0)
    readonly property font fieldFont: sans(15, 550, 0)
    readonly property font noticeFont: sans(15, 650, 0)
    readonly property font problemFont: sans(15, 600, 0)
    readonly property font paneFont: sans(17, 800, 0)
    readonly property font sideFont: sans(15, 650, 0)
    readonly property font sideShownFont: sans(15, 800, 0)
    readonly property font paneKindFont: sans(13, 700, 1)
    readonly property font changeFont: sans(14, 600, 0)
    readonly property font sourceTagsFont: sans(16, 700, 0)
    readonly property font sourceTagFont: mono(16, 700)
    readonly property font stylesHintFont: sans(14, 550, 0)
    readonly property font newLineFont: mono(14, 650)
    readonly property font hintFont: sans(14, 650, 0)
    readonly property font hintSmallFont: sans(13, 650, 0)
    readonly property font undoFont: Qt.font({ family: theme.sansFile.name, pixelSize: 14,
                                              weight: 650, underline: true })
    readonly property font emptyTitleFont: serif(36, 730, -1)
    readonly property font setupTitleFont: serif(35, 730, -1)
    readonly property font sectionFont: serif(26, 730, -0.6)
    readonly property font leafFont: sans(17, 400, 0)
    readonly property font leafStrongFont: sans(17, 700, 0)
    readonly property font linkFont: sans(17, 650, 0)
    readonly property font leafNoteFont: sans(15, 400, 0)
    readonly property font strongFont: sans(16, 750, 0)
    readonly property font columnTitleFont: sans(14, 750, 0)
    readonly property font timeFont: sans(14, 500, 0)
    readonly property font choiceFont: sans(16, 550, 0)
    readonly property font emptyTextFont: sans(19, 400, 0)
    readonly property font codeFont: mono(17, 520)
    readonly property font codeTagFont: mono(17, 700)
    readonly property font glimpseFont: mono(15, 520)
    readonly property font mixerNumberFont: mono(15, 600)
    readonly property font foldFont: mono(16, 600)
}
