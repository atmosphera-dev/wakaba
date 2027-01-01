# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

add_library(wakaba_core STATIC
    addressattempts.cpp addressattempts.h
    addressinput.cpp addressinput.h
    browsingmode.cpp browsingmode.h
    deletefiles.cpp deletefiles.h
    downloadlist.cpp downloadlist.h
    filename.cpp filename.h
    globalsettings.cpp globalsettings.h
    idtext.cpp idtext.h
    jsonfile.cpp jsonfile.h
    listfiles.cpp listfiles.h
    password.cpp password.h
    pointing.h
    popuppolicy.cpp popuppolicy.h
    privatedirectory.cpp privatedirectory.h
    privatefolder.cpp privatefolder.h
    savefolders.cpp savefolders.h
    saveproblem.cpp saveproblem.h
    savecopy.h
    savepublications.cpp savepublications.h
    savetarget.cpp savetarget.h
    siterules.cpp siterules.h
    tablistmodel.cpp tablistmodel.h
    windowlayout.cpp windowlayout.h
)

target_include_directories(wakaba_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
find_package(Qt6 REQUIRED COMPONENTS Network)
target_link_libraries(wakaba_core PUBLIC Qt6::Core PRIVATE Qt6::Network)
# So that the window can use these classes in QML.
qt_extract_metatypes(wakaba_core)
