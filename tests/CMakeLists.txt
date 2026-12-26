# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(Qt6 REQUIRED COMPONENTS Test)
find_package(Python3 3.12 REQUIRED COMPONENTS Interpreter)

function(wakaba_add_test module)
    add_executable(tst_${module} tst_${module}.cpp)
    target_link_libraries(tst_${module} PRIVATE wakaba_core Qt6::Test)
    add_test(NAME ${module} COMMAND tst_${module})
endfunction()

wakaba_add_test(addressinput)
wakaba_add_test(browsingmode)
wakaba_add_test(downloadlist)
wakaba_add_test(filename)
wakaba_add_test(globalsettings)
wakaba_add_test(jsonfile)
wakaba_add_test(popuppolicy)
wakaba_add_test(savefolders)
wakaba_add_test(savetarget)
wakaba_add_test(tablistmodel)
wakaba_add_test(windowlayout)

function(wakaba_add_page_test module)
    wakaba_add_test(${module})
    target_link_libraries(tst_${module} PRIVATE wakaba_page)
endfunction()

wakaba_add_page_test(coordinates)
wakaba_add_page_test(csscolor)
wakaba_add_page_test(domnodes)
wakaba_add_page_test(domtree)
wakaba_add_page_test(inlinestyle)
wakaba_add_page_test(livepage)
wakaba_add_page_test(pageinspector)
wakaba_add_page_test(protocolclient)
wakaba_add_page_test(realpage)
wakaba_add_page_test(sourcelines)
wakaba_add_page_test(sourcemodel)
wakaba_add_page_test(sourcetidy)
wakaba_add_page_test(stylemodel)
wakaba_add_page_test(stylerows)
target_sources(tst_realpage PRIVATE chromium.h)

add_test(NAME fetch_deps
    COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/test_fetch_deps.py
)

if(WAKABA_BUILD_UI)
    add_subdirectory(ui)
endif()
if(WAKABA_BUILD_BROWSER)
    add_subdirectory(browser)
endif()
