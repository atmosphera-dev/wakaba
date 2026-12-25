# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

qt_add_library(wakaba_profiles STATIC
    autolock.cpp autolock.h
)

target_include_directories(wakaba_profiles PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(wakaba_profiles PUBLIC wakaba_core Qt6::Core)
