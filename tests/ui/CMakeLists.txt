# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(Qt6 6.8 REQUIRED COMPONENTS Quick QuickTest)
qt_policy(SET QTP0001 NEW)
qt_policy(SET QTP0004 NEW)

# These draw in memory, so they need neither a screen nor a graphics card.
function(wakaba_add_ui_test name)
    add_test(NAME ui_${name} COMMAND ${ARGN})
    set_tests_properties(ui_${name} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
    )
endfunction()

qt_add_executable(tst_ui tst_ui.cpp)
target_link_libraries(tst_ui PRIVATE
    Qt6::QuickTest wakaba_shellplugin
)
foreach(name controls)
    wakaba_add_ui_test(${name} tst_ui -input ${CMAKE_CURRENT_SOURCE_DIR}/tst_${name}.qml)
endforeach()

foreach(name fonts roundedpicture)
    qt_add_executable(tst_${name} tst_${name}.cpp)
    target_link_libraries(tst_${name} PRIVATE Qt6::Test Qt6::Quick wakaba_shell wakaba_shellplugin)
    wakaba_add_ui_test(${name} tst_${name})
endforeach()
