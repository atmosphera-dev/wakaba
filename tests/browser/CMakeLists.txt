# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(PkgConfig REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS Network)
pkg_check_modules(TESTGLIB REQUIRED IMPORTED_TARGET glib-2.0)

# Tests of single parts of the browser. They show no window.
function(wakaba_add_browser_test module)
    add_executable(tst_${module} tst_${module}.cpp)
    target_link_libraries(tst_${module}
        PRIVATE wakaba_app wakaba_engine Alloy::wrapper Qt6::Test
    )
    wakaba_use_alloy_runtime(tst_${module})
    add_test(NAME ${module} COMMAND tst_${module})
    set_tests_properties(${module} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

wakaba_add_browser_test(activitywatcher)
wakaba_add_browser_test(addressentry)
wakaba_add_browser_test(alloyprofilebackend)
wakaba_add_browser_test(clipboardrules)
wakaba_add_browser_test(encryptedprofile)
wakaba_add_browser_test(engine)
target_link_libraries(tst_engine PRIVATE PkgConfig::TESTGLIB)
wakaba_add_browser_test(inputmapping)
wakaba_add_browser_test(messagepump)
wakaba_add_browser_test(ownpages)
target_link_libraries(tst_ownpages PRIVATE wakaba_local)
wakaba_add_browser_test(platform)
wakaba_add_browser_test(pumpschedule)
wakaba_add_browser_test(siteaddress)
wakaba_add_browser_test(startaddress)
wakaba_add_browser_test(windowtabs)

# Real pages in real windows. These need a desktop session.
qt_add_library(wakaba_browserfortests STATIC
    browserfortests.h
    pageserver.cpp pageserver.h
)
target_include_directories(wakaba_browserfortests PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(wakaba_browserfortests
    PUBLIC wakaba_app wakaba_appplugin Qt6::Network Qt6::Test
)
qt_add_resources(wakaba_browserfortests pages PREFIX / FILES
    BareWindow.qml
    pages/animation.html
    pages/clipboard.html
    pages/closing.html
    pages/colors.html
    pages/cookies.html
    pages/deep.html
    pages/form.html
    pages/input.html
    pages/insisting.html
    pages/long.html
    pages/opened.html
    pages/pointing.html
    pages/popups.html
    pages/refused.html
    pages/strict.css
    pages/strict.html
    pages/volcano.html
)
foreach(name IN ITEMS browserwindow openbook tabs)
    qt_add_executable(tst_${name} tst_${name}.cpp)
    target_include_directories(tst_${name} PRIVATE ${PROJECT_SOURCE_DIR}/tests)
    target_link_libraries(tst_${name} PRIVATE wakaba_browserfortests)
    wakaba_use_alloy_runtime(tst_${name})
    foreach(scale IN ITEMS 1 2)
        add_test(NAME ${name}_scale${scale} COMMAND tst_${name})
        set_tests_properties(${name}_scale${scale} PROPERTIES
            ENVIRONMENT "QT_SCALE_FACTOR=${scale}"
            RUN_SERIAL ON
            TIMEOUT 1200
        )
    endforeach()
endforeach()

# Where there is no graphics card, Qt draws by itself.
foreach(name IN ITEMS browserwindow openbook tabs)
    add_test(NAME ${name}_software COMMAND tst_${name})
    set_tests_properties(${name}_software PROPERTIES
        ENVIRONMENT "QT_QUICK_BACKEND=software"
        RUN_SERIAL ON
        TIMEOUT 1200
    )
endforeach()

# Copying and pasting with other programs. Skipped without a Wayland desktop.
qt_add_executable(tst_clipboardbridge tst_clipboardbridge.cpp)
target_link_libraries(tst_clipboardbridge PRIVATE wakaba_browserfortests)
wakaba_use_alloy_runtime(tst_clipboardbridge)
add_test(NAME clipboardbridge COMMAND tst_clipboardbridge)
set_tests_properties(clipboardbridge PROPERTIES RUN_SERIAL ON TIMEOUT 300)

# The program itself. Closing its window needs a compositor that can be told to.
add_test(NAME program
    COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/test_program.py $<TARGET_FILE:wakaba>
)
set_tests_properties(program PROPERTIES
    RUN_SERIAL ON
    SKIP_RETURN_CODE 77
    TIMEOUT 600
)

# Password profiles with the real Alloy. The program has no screen of its own; the
# script starts it, serves the pages, and searches its files and its memory.
qt_add_executable(profileprobe profileprobe.cpp)
target_link_libraries(profileprobe PRIVATE wakaba_engine Alloy::wrapper Qt6::Quick)
wakaba_use_alloy_runtime(profileprobe)
add_test(NAME profiles
    COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/test_profiles.py $<TARGET_FILE:profileprobe>
)
set_tests_properties(profiles PROPERTIES RUN_SERIAL ON TIMEOUT 2400)
