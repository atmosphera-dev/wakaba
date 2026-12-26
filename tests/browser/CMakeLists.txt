# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(PkgConfig REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS Network)
pkg_check_modules(TESTGLIB REQUIRED IMPORTED_TARGET glib-2.0)

# Tests of single parts of the browser. They show no window.
function(wakaba_add_browser_test module)
    add_executable(tst_${module} tst_${module}.cpp)
    target_link_libraries(tst_${module}
        PRIVATE wakaba_ui wakaba_engine Alloy::wrapper Qt6::Test
    )
    wakaba_use_alloy_runtime(tst_${module})
    add_test(NAME ${module} COMMAND tst_${module})
    set_tests_properties(${module} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

wakaba_add_browser_test(clipboardrules)
wakaba_add_browser_test(engine)
target_link_libraries(tst_engine PRIVATE PkgConfig::TESTGLIB)
wakaba_add_browser_test(inputmapping)
wakaba_add_browser_test(messagepump)
wakaba_add_browser_test(platform)
wakaba_add_browser_test(pumpschedule)
wakaba_add_browser_test(startaddress)

# Pages in the real window. Needs a desktop session.
qt_add_executable(tst_browserwindow
    tst_browserwindow.cpp
    pageserver.cpp pageserver.h
)
qt_add_resources(tst_browserwindow pages PREFIX / FILES
    pages/animation.html
    pages/colors.html
    pages/cookies.html
    pages/input.html
    pages/refused.html
)
target_link_libraries(tst_browserwindow
    PRIVATE wakaba_ui wakaba_uiplugin Qt6::Network Qt6::Test
)
wakaba_use_alloy_runtime(tst_browserwindow)
foreach(scale IN ITEMS 1 2)
    add_test(NAME browserwindow_scale${scale} COMMAND tst_browserwindow)
    set_tests_properties(browserwindow_scale${scale} PROPERTIES
        ENVIRONMENT "QT_SCALE_FACTOR=${scale}"
        RUN_SERIAL ON
        TIMEOUT 300
    )
endforeach()

# Copying and pasting with other programs. Skipped without a Wayland desktop.
qt_add_executable(tst_clipboardbridge
    tst_clipboardbridge.cpp
    pageserver.cpp pageserver.h
)
qt_add_resources(tst_clipboardbridge clipboard_pages PREFIX / FILES pages/clipboard.html)
target_link_libraries(tst_clipboardbridge
    PRIVATE wakaba_ui wakaba_uiplugin Qt6::Network Qt6::Test
)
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
