# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(Qt6 6.8 REQUIRED COMPONENTS Gui Qml Quick)
qt_policy(SET QTP0001 NEW)
qt_policy(SET QTP0004 NEW)

set_source_files_properties(Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_library(wakaba_shell STATIC)
qt_add_qml_module(wakaba_shell
    URI Wakaba.Ui
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/Wakaba/Ui"
    DEPENDENCIES QtQuick
    SOURCES
        matchedrows.cpp matchedrows.h
        passwordinput.cpp passwordinput.h
        roundedpicture.cpp roundedpicture.h
        secrettext.cpp secrettext.h
    QML_FILES
        AddressField.qml
        AddressRow.qml
        Book.qml
        Brand.qml
        BrandMark.qml
        CodeText.qml
        ColorMixer.qml
        ColorSlider.qml
        Colors.js
        DownloadStrip.qml
        EmptyPane.qml
        FlatButton.qml
        FocusRing.qml
        FoldedSource.qml
        FolderChoice.qml
        Geometry.js
        Icon.qml
        InfoBar.qml
        JoiningLine.qml
        LockBar.qml
        LockPage.qml
        NumberScrubber.qml
        Numbers.js
        PagePane.qml
        PaneLabel.qml
        PopupNotice.qml
        ProfileButton.qml
        ProfileColumn.qml
        ScrollArea.qml
        SourceMarkup.js
        SourcePane.qml
        SourceRow.qml
        SourceView.qml
        Spine.qml
        StyleRow.qml
        StylesView.qml
        TabItem.qml
        TabStrip.qml
        Theme.qml
        ThinScrollBar.qml
        Tip.qml
        UiText.qml
        WindowView.qml
    RESOURCES
        fonts/WakabaMono.ttf
        fonts/WakabaSans.ttf
        fonts/WakabaSerif.ttf
)
target_include_directories(wakaba_shell PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(wakaba_shell PUBLIC Qt6::Quick)
