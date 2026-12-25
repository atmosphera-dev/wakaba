# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

# The window is a library so that the tests can open the same one.
qt_add_library(wakaba_ui STATIC)
qt_add_qml_module(wakaba_ui
    URI Wakaba
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/Wakaba"
    DEPENDENCIES QtQuick Wakaba.Engine
    SOURCES startaddress.cpp startaddress.h
    QML_FILES
        BrowserWindow.qml
        Page.qml
)
target_include_directories(wakaba_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(wakaba_ui
    PUBLIC wakaba_engine wakaba_engineplugin
    PRIVATE wakaba_core
)

qt_add_executable(wakaba main.cpp)
target_link_libraries(wakaba PRIVATE wakaba_ui wakaba_uiplugin)
wakaba_use_alloy_runtime(wakaba)
