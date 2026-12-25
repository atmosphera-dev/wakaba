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
wakaba_add_test(globalsettings)
wakaba_add_test(idtext)
wakaba_add_test(jsonfile)
wakaba_add_test(popuppolicy)
wakaba_add_test(tablistmodel)
wakaba_add_test(windowlayout)
wakaba_add_test(localpage)
target_link_libraries(tst_localpage PRIVATE wakaba_local)

function(wakaba_add_profiles_test module)
    wakaba_add_test(${module})
    target_link_libraries(tst_${module} PRIVATE wakaba_profiles)
endfunction()

wakaba_add_profiles_test(autolock)
wakaba_add_profiles_test(password)
wakaba_add_profiles_test(profilehandle)
wakaba_add_profiles_test(profilelistmodel)
wakaba_add_profiles_test(profilepicture)
wakaba_add_profiles_test(profileregistry)
wakaba_add_profiles_test(profilesession)
wakaba_add_profiles_test(profilesessions)

add_test(NAME fetch_deps
    COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/test_fetch_deps.py
)

add_subdirectory(ui)
