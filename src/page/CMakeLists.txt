# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

add_library(wakaba_page STATIC
    csscolor.cpp csscolor.h
    inlinestyle.cpp inlinestyle.h
    protocolclient.cpp protocolclient.h
    protocoltransport.h
    stylerows.cpp stylerows.h
)

target_include_directories(wakaba_page PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(wakaba_page PUBLIC Qt6::Core)
