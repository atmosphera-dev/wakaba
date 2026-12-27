# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

# The window is a library so that the tests can open the same one.
qt_add_library(wakaba_app STATIC)
qt_add_qml_module(wakaba_app
    URI Wakaba
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/Wakaba"
    DEPENDENCIES QtQuick Wakaba.Engine Wakaba.Ui
    SOURCES
        addressentry.cpp addressentry.h
        pagereader.cpp pagereader.h
        startaddress.cpp startaddress.h
        windowtabs.cpp windowtabs.h
    QML_FILES
        BrowserWindow.qml
        DownloadStrips.qml
        FileChooser.qml
        Page.qml
        TabPage.qml
        WindowClosing.qml
)
target_include_directories(wakaba_app PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(wakaba_app
    PUBLIC wakaba_core wakaba_engine wakaba_engineplugin wakaba_ui wakaba_uiplugin wakaba_page
)

qt_add_executable(wakaba main.cpp)
target_link_libraries(wakaba PRIVATE wakaba_app wakaba_appplugin)
wakaba_use_alloy_runtime(wakaba)
