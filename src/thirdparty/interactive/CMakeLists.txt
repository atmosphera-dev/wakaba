# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(Qt6 6.8 REQUIRED COMPONENTS Gui Qml Quick)
qt_policy(SET QTP0001 NEW)

# Our warnings are not meant for files that are not ours.
set_property(DIRECTORY PROPERTY COMPILE_OPTIONS "")

qt_add_library(interactive_scrolling STATIC)
qt_add_qml_module(interactive_scrolling
    URI InterActive
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/InterActive"
    DEPENDENCIES QtQuick
    SOURCES
        ScrollBehavior.cpp ScrollBehavior.h
        ScrollPhysics.cpp ScrollPhysics.h
        WaylandHoldAdapter.cpp WaylandHoldAdapter.h
        standin/Appearance.h
)
target_include_directories(interactive_scrolling PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/standin
)
target_link_libraries(interactive_scrolling PUBLIC Qt6::Quick)

# Fingers that rest on a touchpad are only told by Wayland, in a protocol that Qt doesn't
# pass on. Without its files, coasting can't be stopped that way; all else is the same.
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(HOLD_CLIENT QUIET IMPORTED_TARGET wayland-client)
    pkg_check_modules(HOLD_PROTOCOLS QUIET wayland-protocols)
    pkg_get_variable(HOLD_PROTOCOLS_DIR wayland-protocols pkgdatadir)
endif()
find_program(HOLD_SCANNER wayland-scanner)
set(hold_xml "${HOLD_PROTOCOLS_DIR}/unstable/pointer-gestures/pointer-gestures-unstable-v1.xml")
if(HOLD_CLIENT_FOUND AND HOLD_PROTOCOLS_FOUND AND HOLD_SCANNER AND EXISTS "${hold_xml}")
    enable_language(C)
    set(hold_header "${CMAKE_CURRENT_BINARY_DIR}/pointer-gestures-client.h")
    set(hold_code "${CMAKE_CURRENT_BINARY_DIR}/pointer-gestures-client.c")
    add_custom_command(OUTPUT "${hold_header}" "${hold_code}"
        COMMAND "${HOLD_SCANNER}" client-header "${hold_xml}" "${hold_header}"
        COMMAND "${HOLD_SCANNER}" private-code "${hold_xml}" "${hold_code}"
        DEPENDS "${hold_xml}"
        VERBATIM
    )
    target_sources(interactive_scrolling PRIVATE "${hold_header}" "${hold_code}")
    target_include_directories(interactive_scrolling PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_compile_definitions(interactive_scrolling PRIVATE IA_HAS_WAYLAND_HOLD=1)
    target_link_libraries(interactive_scrolling PRIVATE PkgConfig::HOLD_CLIENT)
    message(STATUS "Resting fingers stop coasting: yes")
else()
    message(STATUS "Resting fingers stop coasting: no, needs wayland-client, wayland-protocols"
        " and wayland-scanner")
endif()
