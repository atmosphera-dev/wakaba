# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(Qt6 6.8 REQUIRED COMPONENTS Qml Quick)
qt_policy(SET QTP0001 NEW)
qt_policy(SET QTP0004 NEW)

# The screens, connected to what is behind them.
qt_add_library(wakaba_window STATIC)
qt_add_qml_module(wakaba_window
    URI Wakaba.Window
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/Wakaba/Window"
    IMPORT_PATH "${CMAKE_BINARY_DIR}/qml"
    DEPENDENCIES QtQuick Wakaba.Ui
    SOURCES
        profilescontroller.cpp profilescontroller.h
        profilesettingseditor.cpp profilesettingseditor.h
        siterecordsmodel.cpp siterecordsmodel.h
    QML_FILES
        LockReasons.js
        ProfilesWindow.qml
        ProfileRecordsPage.qml
        ProfileSettingsPage.qml
)
target_include_directories(wakaba_window PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(wakaba_window PUBLIC
    wakaba_profiles wakaba_ui wakaba_uiplugin Qt6::Quick
)
