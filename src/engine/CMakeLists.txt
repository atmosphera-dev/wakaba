# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(PkgConfig REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS DBus)
pkg_check_modules(GLIB REQUIRED IMPORTED_TARGET glib-2.0)
pkg_check_modules(XCB REQUIRED IMPORTED_TARGET xcb xcb-res xcb-xfixes)

qt_add_library(wakaba_engine STATIC)
qt_add_qml_module(wakaba_engine
    URI Wakaba.Engine
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/Wakaba/Engine"
    DEPENDENCIES QtQuick
    SOURCES
        activitywatcher.cpp activitywatcher.h
        alloyprofilebackend.cpp alloyprofilebackend.h
        clipboardbridge.h clipboardbridge_linux.cpp
        clipboardrules.cpp clipboardrules.h
        clipboardwait.h clipboardwait_linux.cpp
        contexts.cpp contexts.h contexts_p.h
        devtoolsids.h
        devtoolstransport.cpp devtoolstransport.h
        downloadtypes.h
        encryptedprofile.cpp encryptedprofile.h
        engine.cpp engine.h
        engineaddress.cpp engineaddress.h
        filerequest.cpp filerequest.h
        framesource.cpp framesource.h
        historywalk.cpp historywalk.h
        inputmapping.cpp inputmapping.h
        listswatcher.cpp listswatcher.h
        messagepump.cpp messagepump.h
        openpages.cpp openpages.h
        otherplaces.h
        ownpages.cpp ownpages.h
        pageclient.cpp pageclient.h
        pagedialogs.cpp pagedialogs.h
        pagedownloads.cpp pagedownloads.h
        pagefullscreen.cpp pagefullscreen.h
        pagehandlers.cpp pagehandlers.h
        pagesearch.cpp pagesearch.h
        pagetarget.cpp pagetarget.h
        pageview.cpp pageview.h
        platform.h platform_linux.cpp
        xserver.h xserver_linux.cpp
        pointingdevices.cpp pointingdevices.h
        popuprequest.h popuprequest_p.h
        profilepreferences.cpp profilepreferences.h
        pumpschedule.cpp pumpschedule.h
        scriptwatch.cpp scriptwatch.h
        siteaddress.cpp siteaddress.h
        sitegate.cpp sitegate.h
        siterequests.cpp siterequests.h
)

set_source_files_properties(engine.cpp PROPERTIES
    COMPILE_DEFINITIONS "WAKABA_LISTS_CHECKSUM=\"${WAKABA_LISTS_CHECKSUM}\""
)
target_include_directories(wakaba_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# Alloy is private: nothing outside this directory can include its headers.
target_link_libraries(wakaba_engine
    PUBLIC Qt6::Quick wakaba_core wakaba_page wakaba_profiles
    PRIVATE wakaba_local Alloy::wrapper Qt6::DBus PkgConfig::GLIB PkgConfig::XCB
)
