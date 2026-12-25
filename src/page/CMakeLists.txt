# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

add_library(wakaba_page STATIC
    domtree.cpp domtree.h
    sourcelines.cpp sourcelines.h
    sourcemodel.cpp sourcemodel.h
    sourcetidy.cpp sourcetidy.h
)

target_include_directories(wakaba_page PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(wakaba_page PUBLIC Qt6::Core)
