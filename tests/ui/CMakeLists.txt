# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(Qt6 6.8 REQUIRED COMPONENTS Quick QuickTest)
qt_policy(SET QTP0001 NEW)
qt_policy(SET QTP0004 NEW)

# Fake data for the look, in place of a real page and its models.
qt_add_library(wakaba_fakes STATIC)
qt_add_qml_module(wakaba_fakes
    URI Wakaba.Fakes
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml/Wakaba/Fakes"
    IMPORT_PATH "${CMAKE_BINARY_DIR}/qml"
    DEPENDENCIES QtQuick Wakaba.Ui Wakaba.Window
    SOURCES
        fakes/fakebackend.h
        fakes/fakepages.cpp fakes/fakepages.h
        fakes/fakeprofiles.cpp fakes/fakeprofiles.h
        fakes/fakerecordsmodel.cpp fakes/fakerecordsmodel.h
        fakes/fakesourcemodel.cpp fakes/fakesourcemodel.h
        fakes/fakestylemodel.cpp fakes/fakestylemodel.h
    QML_FILES
        fakes/FakePage.qml
        fakes/FakeShell.qml
        fakes/FakeRecords.qml
        fakes/FakeSettings.qml
        fakes/FakeSetup.qml
        fakes/FakeWindow.qml
        fakes/Preview.qml
    RESOURCES
        fakes/pictures/general.svg
        fakes/pictures/night-sky.png
        fakes/pictures/no-such-place.png
        fakes/pictures/not-an-address.png
        fakes/pictures/personal.svg
        fakes/pictures/school.svg
        fakes/pictures/stopped.png
        fakes/pictures/volcanoes-76.png
        fakes/pictures/volcanoes-narrow.png
        fakes/pictures/volcanoes-red.png
        fakes/pictures/volcanoes-wide.png
        fakes/pictures/volcanoes.png
)
target_include_directories(wakaba_fakes PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/fakes)
target_link_libraries(wakaba_fakes PUBLIC
    Qt6::Quick wakaba_ui wakaba_uiplugin wakaba_window wakaba_windowplugin
)

qt_add_executable(wakaba_preview preview.cpp)
target_link_libraries(wakaba_preview PRIVATE Qt6::Quick wakaba_fakes wakaba_fakesplugin
    wakaba_local
)

# These draw in memory, so they need neither a screen nor a graphics card.
function(wakaba_add_ui_test name)
    add_test(NAME ui_${name} COMMAND ${ARGN})
    set_tests_properties(ui_${name} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
    )
endfunction()

qt_add_executable(tst_ui tst_ui.cpp)
target_link_libraries(tst_ui PRIVATE
    Qt6::QuickTest wakaba_uiplugin wakaba_fakes wakaba_fakesplugin
)
foreach(name controls functions scrollarea matchedrows sourceview stylesview book lockpage tabstrip
        profilecolumn lockmark colormixer downloadstrip windowview words setup records
        settings changepassword sitesettings places shell questioncard busycard pagemenu appmenu aboutcard compact)
    wakaba_add_ui_test(${name} tst_ui -input ${CMAKE_CURRENT_SOURCE_DIR}/tst_${name}.qml)
endforeach()

set_property(TEST ui_records APPEND PROPERTY ENVIRONMENT "LC_ALL=en_US.UTF-8")

add_test(NAME ui_icons COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/test_icons.py)

foreach(name altkey codewrap fonts heldkeys passwordinput pointeraim profileicons quickdialogsurface roundedpicture rowheights
        rowview secrettext sourcemeasure sourceplaces tagrows wheelsteps)
    qt_add_executable(tst_${name} tst_${name}.cpp)
    target_link_libraries(tst_${name} PRIVATE Qt6::Test Qt6::Quick wakaba_ui wakaba_uiplugin)
    wakaba_add_ui_test(${name} tst_${name})
endforeach()

# The way of a password from the keyboard to the backend.
qt_add_executable(tst_passwordpath tst_passwordpath.cpp)
target_link_libraries(tst_passwordpath PRIVATE Qt6::Test wakaba_fakes wakaba_fakesplugin)
wakaba_add_ui_test(passwordpath tst_passwordpath)

# The same with the pages around it, in two windows.
qt_add_executable(tst_passwordwindows tst_passwordwindows.cpp)
target_link_libraries(tst_passwordwindows PRIVATE Qt6::Test wakaba_fakes wakaba_fakesplugin)
wakaba_add_ui_test(passwordwindows tst_passwordwindows)

qt_add_executable(tst_profilescontroller tst_profilescontroller.cpp)
target_link_libraries(tst_profilescontroller PRIVATE Qt6::Test wakaba_fakes wakaba_fakesplugin)
wakaba_add_ui_test(profilescontroller tst_profilescontroller)

# The source under a touchpad.
qt_add_executable(tst_touchpad tst_touchpad.cpp)
target_link_libraries(tst_touchpad PRIVATE Qt6::Test wakaba_fakes wakaba_fakesplugin)
wakaba_add_ui_test(touchpad tst_touchpad)
