# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(PkgConfig REQUIRED)
pkg_check_modules(GUMBO REQUIRED IMPORTED_TARGET gumbo)

add_library(wakaba_page STATIC
    coordinates.cpp coordinates.h
    csscolor.cpp csscolor.h
    domnodes.cpp domnodes.h
    domtree.cpp domtree.h
    editsteps.cpp editsteps.h
    firstheading.cpp firstheading.h
    htmltext.cpp htmltext.h
    inlinestyle.cpp inlinestyle.h
    livepage.cpp livepage.h
    pageinspector.cpp pageinspector.h
    pagereport.cpp pagereport.h
    protocolclient.cpp protocolclient.h
    protocoltransport.h
    sourcelines.cpp sourcelines.h
    sourcemodel.cpp sourcemodel.h
    sourcetidy.cpp sourcetidy.h
    styleeditor.cpp styleeditor.h
    stylemodel.cpp stylemodel.h
    stylerows.cpp stylerows.h
    valueeditor.cpp valueeditor.h
    writtentext.cpp writtentext.h
)

qt_add_resources(wakaba_page pagewatcher PREFIX /wakaba/page FILES pagewatcher.js)

target_include_directories(wakaba_page PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(wakaba_page PUBLIC wakaba_core Qt6::Core PRIVATE PkgConfig::GUMBO)
# So that the window can use these classes in QML.
qt_extract_metatypes(wakaba_page)
