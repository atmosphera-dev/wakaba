# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(PkgConfig REQUIRED)
pkg_check_modules(GLIB REQUIRED IMPORTED_TARGET glib-2.0)

qt_add_library(wakaba_engine STATIC
    engine.cpp engine.h
    messagepump.cpp messagepump.h
    platform.h platform_linux.cpp
    pumpschedule.cpp pumpschedule.h
)

target_include_directories(wakaba_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# Alloy is private: nothing outside this directory can include its headers.
target_link_libraries(wakaba_engine
    PUBLIC Qt6::Gui
    PRIVATE Alloy::wrapper PkgConfig::GLIB
)
