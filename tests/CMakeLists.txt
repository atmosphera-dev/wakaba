# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(Qt6 REQUIRED COMPONENTS Test)
find_package(Python3 3.12 REQUIRED COMPONENTS Interpreter)

function(wakaba_add_test module)
    add_executable(tst_${module} tst_${module}.cpp)
    target_link_libraries(tst_${module} PRIVATE wakaba_core Qt6::Test)
    add_test(NAME ${module} COMMAND tst_${module})
endfunction()

wakaba_add_test(addressattempts)
wakaba_add_test(addressinput)
wakaba_add_test(browsingmode)
wakaba_add_test(deletefiles)
wakaba_add_test(downloadlist)
wakaba_add_test(filename)
wakaba_add_test(globalsettings)
wakaba_add_test(idtext)
wakaba_add_test(jsonfile)
wakaba_add_test(listfiles)
wakaba_add_test(password)
wakaba_add_test(popuppolicy)
wakaba_add_test(privatedirectory)
wakaba_add_test(privatefolder)
wakaba_add_test(savefolders)
wakaba_add_test(savetarget)
wakaba_add_test(savepublications)
wakaba_add_test(siterules)
wakaba_add_test(tablistmodel)
wakaba_add_test(windowlayout)
wakaba_add_test(localpage)
target_link_libraries(tst_localpage PRIVATE wakaba_local)

if(WAKABA_BUILD_UI)
    function(wakaba_add_profiles_test module)
        wakaba_add_test(${module})
        target_link_libraries(tst_${module} PRIVATE wakaba_profiles)
    endfunction()

    wakaba_add_profiles_test(autolock)
    wakaba_add_profiles_test(profilehandle)
    wakaba_add_profiles_test(profilelistmodel)
    wakaba_add_profiles_test(profilepicture)
    wakaba_add_profiles_test(profileregistry)
    wakaba_add_profiles_test(profilesession)
    wakaba_add_profiles_test(profilesessions)
    wakaba_add_test(profilepages)
    target_link_libraries(tst_profilepages PRIVATE wakaba_window wakaba_windowplugin)
    set_tests_properties(profilepages PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
endif()

function(wakaba_add_page_test module)
    wakaba_add_test(${module})
    target_link_libraries(tst_${module} PRIVATE wakaba_page)
endfunction()

wakaba_add_page_test(coordinates)
wakaba_add_page_test(csscolor)
wakaba_add_page_test(domnodes)
wakaba_add_page_test(domtree)
wakaba_add_page_test(editsteps)
wakaba_add_page_test(firstheading)
wakaba_add_page_test(htmltext)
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
wakaba_add_page_test(valueeditor)
wakaba_add_page_test(writtentext)
target_sources(tst_realpage PRIVATE chromium.h)

add_test(NAME fetch_deps
    COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/test_fetch_deps.py
)
add_test(NAME browser_proofs
    COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/test_browser_proofs.py
)

add_test(NAME packages
    COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/test_packages.py
)

add_test(NAME commit
    COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/test_commit.py ${CMAKE_COMMAND}
)

find_program(WAKABA_LUPDATE NAMES lupdate6 lupdate PATH_SUFFIXES "${QT6_INSTALL_BINS}")
if(WAKABA_LUPDATE)
    add_test(NAME wording
        COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/test_wording.py ${WAKABA_LUPDATE}
    )
endif()

if(WAKABA_BUILD_UI)
    add_subdirectory(ui)
endif()
if(WAKABA_BUILD_BROWSER)
    add_subdirectory(browser)
endif()
