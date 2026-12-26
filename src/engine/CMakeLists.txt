# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(PkgConfig REQUIRED)
pkg_check_modules(GLIB REQUIRED IMPORTED_TARGET glib-2.0)

qt_add_library(wakaba_engine STATIC)
qt_add_qml_module(wakaba_engine
    URI Wakaba.Engine
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/Wakaba/Engine"
    SOURCES
        activitywatcher.cpp activitywatcher.h
        alloyprofilebackend.cpp alloyprofilebackend.h
        contexts.cpp contexts.h contexts_p.h
        encryptedprofile.cpp encryptedprofile.h
        engine.cpp engine.h
        framesource.cpp framesource.h
        inputmapping.cpp inputmapping.h
        messagepump.cpp messagepump.h
        openpages.cpp openpages.h
        pageclient.cpp pageclient.h
        pageview.cpp pageview.h
        platform.h platform_linux.cpp
        profilepreferences.cpp profilepreferences.h
        pumpschedule.cpp pumpschedule.h
        siteaddress.cpp siteaddress.h
)

target_include_directories(wakaba_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# Alloy is private: nothing outside this directory can include its headers.
target_link_libraries(wakaba_engine
    PUBLIC wakaba_profiles Qt6::Quick
    PRIVATE Alloy::wrapper PkgConfig::GLIB
)
