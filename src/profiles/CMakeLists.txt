# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(Qt6 REQUIRED COMPONENTS Gui)

qt_add_library(wakaba_profiles STATIC
    autolock.cpp autolock.h
    profilebackend.h
    profilehandle.cpp profilehandle.h
    profilelistmodel.cpp profilelistmodel.h
    profilepicture.cpp profilepicture.h
    profileregistry.cpp profileregistry.h
    profilesession.cpp profilesession.h
    profilesessions.cpp profilesessions.h
    profilesettings.h
    siterecords.h
)

qt_add_resources(wakaba_profiles wakaba_profiles
    PREFIX /wakaba/profiles
    FILES default.png
)

target_include_directories(wakaba_profiles PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(wakaba_profiles PUBLIC wakaba_core Qt6::Core Qt6::Gui)
