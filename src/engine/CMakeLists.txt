# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(PkgConfig REQUIRED)
pkg_check_modules(GLIB REQUIRED IMPORTED_TARGET glib-2.0)
pkg_check_modules(XCB REQUIRED IMPORTED_TARGET xcb xcb-res xcb-xfixes)

qt_add_library(wakaba_engine STATIC)
qt_add_qml_module(wakaba_engine
    URI Wakaba.Engine
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/Wakaba/Engine"
    DEPENDENCIES QtQuick
    SOURCES
        clipboardbridge.h clipboardbridge_linux.cpp
        clipboardrules.cpp clipboardrules.h
        clipboardwait.h clipboardwait_linux.cpp
        contexts.cpp contexts.h contexts_p.h
        devtoolstransport.cpp devtoolstransport.h
        engine.cpp engine.h
        filerequest.cpp filerequest.h
        framesource.cpp framesource.h
        inputmapping.cpp inputmapping.h
        messagepump.cpp messagepump.h
        openpages.cpp openpages.h
        pageclient.cpp pageclient.h
        pagedialogs.cpp pagedialogs.h
        pagehandlers.cpp pagehandlers.h
        pagetarget.cpp pagetarget.h
        pageview.cpp pageview.h
        platform.h platform_linux.cpp
        pumpschedule.cpp pumpschedule.h
)

target_include_directories(wakaba_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# Alloy is private: nothing outside this directory can include its headers.
target_link_libraries(wakaba_engine
    PUBLIC Qt6::Quick wakaba_page
    PRIVATE Alloy::wrapper PkgConfig::GLIB PkgConfig::XCB
)
