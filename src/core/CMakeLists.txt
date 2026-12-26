# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

add_library(wakaba_core STATIC
    addressattempts.cpp addressattempts.h
    addressinput.cpp addressinput.h
    browsingmode.cpp browsingmode.h
    globalsettings.cpp globalsettings.h
    idtext.cpp idtext.h
    jsonfile.cpp jsonfile.h
    password.cpp password.h
    popuppolicy.cpp popuppolicy.h
    tablistmodel.cpp tablistmodel.h
    windowlayout.cpp windowlayout.h
)

target_include_directories(wakaba_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(wakaba_core PUBLIC Qt6::Core)
qt_extract_metatypes(wakaba_core)
