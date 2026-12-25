# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(Qt6 REQUIRED COMPONENTS Gui)

qt_add_library(wakaba_profiles STATIC
    autolock.cpp autolock.h
    password.cpp password.h
    profilebackend.h
    profilehandle.cpp profilehandle.h
    profilepicture.cpp profilepicture.h
    profileregistry.cpp profileregistry.h
    profilesession.cpp profilesession.h
    profilesessions.cpp profilesessions.h
)

target_include_directories(wakaba_profiles PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(wakaba_profiles PUBLIC wakaba_core Qt6::Core Qt6::Gui)
