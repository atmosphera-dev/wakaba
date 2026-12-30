# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

# The window is a library so that the tests can open the same one.
qt_add_library(wakaba_app STATIC)
qt_add_qml_module(wakaba_app
    URI Wakaba
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/Wakaba"
    DEPENDENCIES QtQuick Wakaba.Engine Wakaba.Ui Wakaba.Window
    SOURCES
        aboutwakaba.cpp aboutwakaba.h
        addressentry.cpp addressentry.h
        browserwindows.cpp browserwindows.h
        computersettings.cpp computersettings.h
        dialogkeeper.cpp dialogkeeper.h
        entryclosing.cpp entryclosing.h
        entrycontexts.cpp entrycontexts.h
        frameaction.cpp frameaction.h
        openentries.cpp openentries.h
        openwindows.cpp openwindows.h
        pagereader.cpp pagereader.h
        profilebrowsers.cpp profilebrowsers.h
        profileclosing.cpp profileclosing.h
        profileholders.cpp profileholders.h
        profilewindows.cpp profilewindows.h
        startaddress.cpp startaddress.h
        untiltheend.cpp untiltheend.h
        windowentries.cpp windowentries.h
        windowtabs.cpp windowtabs.h
    QML_FILES
        BrowserWindow.qml
        BrowsingOwner.qml
        BrowsingView.qml
        DesktopDialog.qml
        DownloadStrips.qml
        FileChooser.qml
        Page.qml
        ProfileBrowserWindow.qml
        ProfilePictureChooser.qml
        ProfilePlaces.qml
        ProfileTabs.qml
        TabPage.qml
        WindowClosing.qml
)
target_include_directories(wakaba_app PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(wakaba_app
    PUBLIC wakaba_core wakaba_engine wakaba_engineplugin wakaba_ui wakaba_uiplugin wakaba_page
        wakaba_window wakaba_windowplugin
)

# What "About" says. The commit is looked up at every build.
set(WAKABA_COMMIT "" CACHE STRING "The commit, where the source comes without its history")
set(generated "${CMAKE_CURRENT_BINARY_DIR}/generated")
add_custom_target(wakaba_commit
    COMMAND ${CMAKE_COMMAND} "-DSOURCE=${PROJECT_SOURCE_DIR}" "-DHEADER=${generated}/commit.h"
        "-DCOMMIT=${WAKABA_COMMIT}" -P "${PROJECT_SOURCE_DIR}/cmake/Commit.cmake"
    BYPRODUCTS "${generated}/commit.h"
    VERBATIM
)
add_dependencies(wakaba_app wakaba_commit)
target_include_directories(wakaba_app PRIVATE "${generated}")
file(READ "${ALLOY_SDK_DIR}/VERSION.json" alloy_version)
string(JSON alloy GET "${alloy_version}" alloy)
string(JSON chromium GET "${alloy_version}" chromium)
set_source_files_properties(aboutwakaba.cpp PROPERTIES COMPILE_DEFINITIONS
    "WAKABA_VERSION=\"${PROJECT_VERSION}\";WAKABA_ALLOY_VERSION=\"${alloy}\";WAKABA_CHROMIUM_VERSION=\"${chromium}\""
)

# Its licenses.
qt_add_resources(wakaba_app license_wakaba PREFIX "/licenses/wakaba"
    BASE "${PROJECT_SOURCE_DIR}/LICENSES"
    FILES "${PROJECT_SOURCE_DIR}/LICENSES/GPL-3.0-or-later.txt"
)
qt_add_resources(wakaba_app license_fonts PREFIX "/licenses/fonts"
    BASE "${PROJECT_SOURCE_DIR}/src/ui/fonts"
    FILES
        "${PROJECT_SOURCE_DIR}/src/ui/fonts/WakabaMono-LICENSE.txt"
        "${PROJECT_SOURCE_DIR}/src/ui/fonts/WakabaSans-LICENSE.txt"
        "${PROJECT_SOURCE_DIR}/src/ui/fonts/WakabaSerif-LICENSE.txt"
)
qt_add_resources(wakaba_app license_alloy PREFIX "/licenses/alloy"
    BASE "${ALLOY_SDK_DIR}/LICENSES"
    FILES
        "${ALLOY_SDK_DIR}/LICENSES/Alloy-LICENSE.md"
        "${ALLOY_SDK_DIR}/LICENSES/Brave-LICENSE"
        "${ALLOY_SDK_DIR}/LICENSES/CEF-LICENSE.txt"
        "${ALLOY_SDK_DIR}/LICENSES/COPYING"
        "${ALLOY_SDK_DIR}/LICENSES/COPYING.LESSER"
        "${ALLOY_SDK_DIR}/LICENSES/Chromium-LICENSE"
)

qt_add_executable(wakaba main.cpp)
target_link_libraries(wakaba PRIVATE wakaba_app wakaba_appplugin)
wakaba_use_alloy_runtime(wakaba)
