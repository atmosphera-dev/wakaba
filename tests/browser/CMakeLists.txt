# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(PkgConfig REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS DBus Network)
pkg_check_modules(TESTGLIB REQUIRED IMPORTED_TARGET glib-2.0)
pkg_check_modules(TESTXCB REQUIRED IMPORTED_TARGET xcb)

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

wakaba_add_browser_test(aboutwakaba)
target_compile_definitions(tst_aboutwakaba PRIVATE "WAKABA_LISTS_DIR=\"${WAKABA_LISTS_DIR}\"")
wakaba_add_browser_test(activitywatcher)
wakaba_add_browser_test(addressentry)
wakaba_add_browser_test(alloyprofilebackend)
wakaba_add_browser_test(computersettings)
target_include_directories(tst_computersettings PRIVATE ${PROJECT_SOURCE_DIR}/tests)
wakaba_add_browser_test(pointingdevices)
wakaba_add_browser_test(profilepreferences)
wakaba_add_browser_test(clipboardrules)
wakaba_add_browser_test(encryptedprofile)
wakaba_add_browser_test(engineaddress)
wakaba_add_browser_test(engine)
target_link_libraries(tst_engine PRIVATE PkgConfig::TESTGLIB)
wakaba_add_browser_test(filerequest)
wakaba_add_browser_test(frameaction)
wakaba_add_browser_test(inputmapping)
wakaba_add_browser_test(listswatcher)
wakaba_add_browser_test(messagepump)
wakaba_add_browser_test(onlyprogram)
wakaba_add_browser_test(openpages)
wakaba_add_browser_test(pageclient)
target_link_libraries(tst_pageclient PRIVATE wakaba_local)
wakaba_add_browser_test(ownpages)
target_link_libraries(tst_ownpages PRIVATE wakaba_local)
wakaba_add_browser_test(pagedialogs)
wakaba_add_browser_test(pagedownloads)
wakaba_add_browser_test(historywalk)
wakaba_add_browser_test(pagefullscreen)
wakaba_add_browser_test(pagesearch)
wakaba_add_browser_test(pagetarget)
wakaba_add_browser_test(place)
wakaba_add_browser_test(platform)
target_link_libraries(tst_platform PRIVATE PkgConfig::TESTXCB)
wakaba_add_browser_test(recorddraining)
wakaba_add_browser_test(pumpschedule)
wakaba_add_browser_test(scriptwatch)
wakaba_add_browser_test(siteaddress)
wakaba_add_browser_test(startaddress)
wakaba_add_browser_test(windowentries)
wakaba_add_browser_test(windowfullscreen)
wakaba_add_browser_test(windowtabs)

qt_add_executable(tst_problemwindow tst_problemwindow.cpp)
target_link_libraries(tst_problemwindow PRIVATE wakaba_app wakaba_appplugin Qt6::Test)
wakaba_use_alloy_runtime(tst_problemwindow)
add_test(NAME problemwindow COMMAND tst_problemwindow)
set_tests_properties(problemwindow PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Real pages in real windows. These need a desktop session.
qt_add_library(wakaba_browserfortests STATIC
    browserfortests.h clipboardfortests.h windowfortests.h
    pageserver.cpp pageserver.h
)
target_include_directories(wakaba_browserfortests PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(wakaba_browserfortests
    PUBLIC wakaba_app wakaba_appplugin Qt6::Network Qt6::Test
)
qt_add_resources(wakaba_browserfortests pages PREFIX / FILES
    BareWindow.qml
    DownloadsWindow.qml
    TwoPages.qml
    pages/animation.html
    pages/arrived.html
    pages/asking.html
    pages/clipboard.html
    pages/closing.html
    pages/colors.html
    pages/cookies.html
    pages/deep.html
    pages/dialogs.html
    pages/downloads.html
    pages/editing.html
    pages/form.html
    pages/input.html
    pages/fullscreen.html
    pages/insisting.html
    pages/kolibri.html
    pages/links.html
    pages/long.html
    pages/looping.html
    pages/menu.html
    pages/nagging.html
    pages/opened.html
    pages/pointing.html
    pages/popups.html
    pages/refused.html
    pages/search.html
    pages/strict.css
    pages/strict.html
    pages/volcano.html
)
foreach(name IN ITEMS browserwindow dialogs openbook quitting tabs)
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

# Native waiting is qualified without an application-owned primer or gate.
add_library(holdfilters SHARED holdfilters.cpp)
target_link_libraries(holdfilters PRIVATE ${CMAKE_DL_LIBS})
set_target_properties(holdfilters PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${WAKABA_BIN_DIR}")
add_test(NAME filtersfirst
    COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/test_filtersfirst.py
        $<TARGET_FILE:windowprobe> $<TARGET_FILE:holdfilters>
)
set_tests_properties(filtersfirst PROPERTIES RUN_SERIAL ON SKIP_RETURN_CODE 77 TIMEOUT 1200)

# Closing while the page is on its way somewhere, or still waits for the lists.
qt_add_executable(tst_closingnavigation tst_closingnavigation.cpp)
target_include_directories(tst_closingnavigation PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(tst_closingnavigation PRIVATE wakaba_browserfortests Alloy::wrapper)
wakaba_use_alloy_runtime(tst_closingnavigation)
add_test(NAME closingnavigation COMMAND tst_closingnavigation)
add_test(NAME closingfilters
    COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/test_closingfilters.py
        $<TARGET_FILE:tst_closingnavigation> $<TARGET_FILE:holdfilters>
)
set_tests_properties(closingnavigation closingfilters PROPERTIES RUN_SERIAL ON TIMEOUT 1500)

add_library(holdprovider SHARED holdprovider.cpp)
target_link_libraries(holdprovider PRIVATE ${CMAKE_DL_LIBS})
set_target_properties(holdprovider PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${WAKABA_BIN_DIR}")
add_test(NAME providerdependencies
    COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/test_providerdependencies.py
        $<TARGET_FILE:windowprobe> $<TARGET_FILE:holdprovider>
)
set_tests_properties(providerdependencies PROPERTIES RUN_SERIAL ON SKIP_RETURN_CODE 77 TIMEOUT 1200)
add_test(NAME nativecompatibility
    COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/test_nativecompatibility.py
        $<TARGET_FILE:windowprobe>
)
set_tests_properties(nativecompatibility PROPERTIES RUN_SERIAL ON SKIP_RETURN_CODE 77 TIMEOUT 1200)

target_link_libraries(tst_browserwindow PRIVATE wakaba_local Alloy::wrapper)

# Downloads, edits and the order of questions are the same at every scale.
foreach(name IN ITEMS downloads pageedits stopmessages tabquestions windowdownloads)
    qt_add_executable(tst_${name} tst_${name}.cpp fileserver.h)
    target_include_directories(tst_${name} PRIVATE ${PROJECT_SOURCE_DIR}/tests)
    target_link_libraries(tst_${name} PRIVATE wakaba_browserfortests Alloy::wrapper)
    wakaba_use_alloy_runtime(tst_${name})
    add_test(NAME ${name} COMMAND tst_${name})
    set_tests_properties(${name} PROPERTIES RUN_SERIAL ON TIMEOUT 1500)
endforeach()

# Where there is no graphics card, Qt draws by itself.
foreach(name IN ITEMS browserwindow dialogs openbook tabs)
    add_test(NAME ${name}_software COMMAND tst_${name})
    set_tests_properties(${name}_software PROPERTIES
        ENVIRONMENT "QT_QUICK_BACKEND=software"
        RUN_SERIAL ON
        TIMEOUT 1200
    )
endforeach()

# Two unlocked profiles using the production owners and shared screen.
qt_add_executable(tst_profiletabs tst_profiletabs.cpp fileserver.h)
target_include_directories(tst_profiletabs PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(tst_profiletabs PRIVATE wakaba_browserfortests Alloy::wrapper)
wakaba_use_alloy_runtime(tst_profiletabs)
add_test(NAME profiletabs COMMAND tst_profiletabs)
set_tests_properties(profiletabs PROPERTIES RUN_SERIAL ON TIMEOUT 1200)

# The lists of sites of a profile, with every way to a page.
qt_add_executable(tst_sitelists tst_sitelists.cpp siteserver.h)
target_include_directories(tst_sitelists PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(tst_sitelists PRIVATE wakaba_browserfortests)
wakaba_use_alloy_runtime(tst_sitelists)
add_test(NAME sitelists COMMAND tst_sitelists)
set_tests_properties(sitelists PROPERTIES RUN_SERIAL ON TIMEOUT 1500)

qt_add_executable(tst_profileflow tst_profileflow.cpp profilewindowfortests.h)
target_include_directories(tst_profileflow PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(tst_profileflow PRIVATE wakaba_browserfortests Alloy::wrapper)
wakaba_use_alloy_runtime(tst_profileflow)
add_test(NAME profileflow COMMAND tst_profileflow)
set_tests_properties(profileflow PROPERTIES RUN_SERIAL ON TIMEOUT 1200)

qt_add_executable(tst_profilelocking tst_profilelocking.cpp)
target_include_directories(tst_profilelocking PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(tst_profilelocking PRIVATE wakaba_browserfortests Alloy::wrapper)
wakaba_use_alloy_runtime(tst_profilelocking)
add_test(NAME profilelocking COMMAND tst_profilelocking)
set_tests_properties(profilelocking PROPERTIES RUN_SERIAL ON TIMEOUT 600)

qt_add_executable(tst_profilelockpages tst_profilelockpages.cpp profilewindowfortests.h)
target_include_directories(tst_profilelockpages PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(tst_profilelockpages PRIVATE wakaba_browserfortests Alloy::wrapper)
wakaba_use_alloy_runtime(tst_profilelockpages)
add_test(NAME profilelockpages COMMAND tst_profilelockpages)
set_tests_properties(profilelockpages PROPERTIES RUN_SERIAL ON TIMEOUT 1200)

qt_add_executable(tst_windows tst_windows.cpp programfortests.h)
target_include_directories(tst_windows PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(tst_windows PRIVATE wakaba_browserfortests Alloy::wrapper)
wakaba_use_alloy_runtime(tst_windows)
add_test(NAME windows COMMAND Python3::Interpreter -B
    ${CMAKE_CURRENT_SOURCE_DIR}/on_xserver.py $<TARGET_FILE:tst_windows>)
set_tests_properties(windows PROPERTIES RUN_SERIAL ON TIMEOUT 1200 SKIP_RETURN_CODE 77)

qt_add_executable(tst_searching tst_searching.cpp pageinuse.h programfortests.h)
target_include_directories(tst_searching PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(tst_searching PRIVATE wakaba_browserfortests Alloy::wrapper)
wakaba_use_alloy_runtime(tst_searching)
add_test(NAME searching COMMAND Python3::Interpreter -B
    ${CMAKE_CURRENT_SOURCE_DIR}/on_xserver.py --window-manager openbox $<TARGET_FILE:tst_searching>)
set_tests_properties(searching PROPERTIES RUN_SERIAL ON TIMEOUT 1200 SKIP_RETURN_CODE 77)

qt_add_executable(tst_fullscreen tst_fullscreen.cpp programfortests.h)
target_include_directories(tst_fullscreen PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(tst_fullscreen PRIVATE wakaba_browserfortests Alloy::wrapper)
wakaba_use_alloy_runtime(tst_fullscreen)
add_test(NAME fullscreen COMMAND Python3::Interpreter -B
    ${CMAKE_CURRENT_SOURCE_DIR}/on_xserver.py --window-manager openbox $<TARGET_FILE:tst_fullscreen>)
set_tests_properties(fullscreen PROPERTIES RUN_SERIAL ON TIMEOUT 1200 SKIP_RETURN_CODE 77)

qt_add_executable(tst_startwindows tst_startwindows.cpp profilewindowfortests.h)
target_include_directories(tst_startwindows PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(tst_startwindows PRIVATE wakaba_browserfortests Alloy::wrapper)
wakaba_use_alloy_runtime(tst_startwindows)
add_test(NAME startwindows COMMAND Python3::Interpreter -B
    ${CMAKE_CURRENT_SOURCE_DIR}/on_xserver.py --window-manager openbox $<TARGET_FILE:tst_startwindows>)
set_tests_properties(startwindows PROPERTIES RUN_SERIAL ON TIMEOUT 1200 SKIP_RETURN_CODE 77)

qt_add_executable(tst_profileplaces tst_profileplaces.cpp profilewindowfortests.h)
target_include_directories(tst_profileplaces PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(tst_profileplaces PRIVATE wakaba_browserfortests Alloy::wrapper)
wakaba_use_alloy_runtime(tst_profileplaces)
add_test(NAME profileplaces COMMAND Python3::Interpreter -B
    ${CMAKE_CURRENT_SOURCE_DIR}/on_xserver.py --window-manager openbox $<TARGET_FILE:tst_profileplaces>)
set_tests_properties(profileplaces PROPERTIES RUN_SERIAL ON TIMEOUT 1200 SKIP_RETURN_CODE 77)

qt_add_executable(profileflowprobe profileflowprobe.cpp profilewindowfortests.h)
target_include_directories(profileflowprobe PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(profileflowprobe PRIVATE wakaba_browserfortests Alloy::wrapper)
wakaba_use_alloy_runtime(profileflowprobe)
add_test(NAME profileflow_memory
    COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/test_profileflow_memory.py
        $<TARGET_FILE:profileflowprobe>
)
set_tests_properties(profileflow_memory PROPERTIES RUN_SERIAL ON TIMEOUT 1800 SKIP_RETURN_CODE 77)

# Closing file dialogs. With a bus of its own, where it can be the portal.
add_executable(tst_dialogkeeper tst_dialogkeeper.cpp)
target_include_directories(tst_dialogkeeper PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(tst_dialogkeeper
    PRIVATE wakaba_app wakaba_engine Alloy::wrapper Qt6::DBus Qt6::Test
)
wakaba_use_alloy_runtime(tst_dialogkeeper)
find_program(DBUS_RUN_SESSION dbus-run-session)
if(DBUS_RUN_SESSION)
    set(on_own_bus ${DBUS_RUN_SESSION} --)
endif()
add_test(NAME dialogkeeper COMMAND ${on_own_bus} $<TARGET_FILE:tst_dialogkeeper>)
set_tests_properties(dialogkeeper PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# What other programs see of Wakaba on the session bus: the service alone, and the program.
add_executable(tst_busservice tst_busservice.cpp)
target_link_libraries(tst_busservice
    PRIVATE wakaba_app wakaba_engine Alloy::wrapper Qt6::DBus Qt6::Test
)
wakaba_use_alloy_runtime(tst_busservice)
add_test(NAME busservice COMMAND ${on_own_bus} $<TARGET_FILE:tst_busservice>)
set_tests_properties(busservice PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
if(DBUS_RUN_SESSION)
    set_property(TEST busservice APPEND PROPERTY ENVIRONMENT "WAKABA_TEST_OWN_BUS=1")
endif()
add_test(NAME bus
    COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/test_bus.py $<TARGET_FILE:wakaba>
)
set_tests_properties(bus PROPERTIES RUN_SERIAL ON SKIP_RETURN_CODE 77 TIMEOUT 600)

# What is left of a link that came that way.
qt_add_executable(busprobe busprobe.cpp programfortests.h)
target_include_directories(busprobe PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(busprobe PRIVATE wakaba_browserfortests Alloy::wrapper)
wakaba_use_alloy_runtime(busprobe)
add_test(NAME busmemory COMMAND Python3::Interpreter -B
    ${CMAKE_CURRENT_SOURCE_DIR}/on_xserver.py --window-manager openbox
    ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/test_busmemory.py
        $<TARGET_FILE:wakaba> $<TARGET_FILE:busprobe>)
set_tests_properties(busmemory PROPERTIES RUN_SERIAL ON SKIP_RETURN_CODE 77 TIMEOUT 1800)

# Copying and pasting with other programs. Skipped without a Wayland desktop.
qt_add_executable(tst_clipboardbridge tst_clipboardbridge.cpp)
target_link_libraries(tst_clipboardbridge PRIVATE wakaba_browserfortests PkgConfig::TESTXCB)
wakaba_use_alloy_runtime(tst_clipboardbridge)
add_test(NAME clipboardbridge COMMAND tst_clipboardbridge)
set_tests_properties(clipboardbridge PROPERTIES RUN_SERIAL ON SKIP_RETURN_CODE 77 TIMEOUT 300)

# Copying and pasting where Qt and the engine share the clipboard of an X server. Each
# test gets a server of its own, one also a window manager.
qt_add_executable(tst_sharedclipboard tst_sharedclipboard.cpp)
target_include_directories(tst_sharedclipboard PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(tst_sharedclipboard PRIVATE wakaba_browserfortests)
wakaba_use_alloy_runtime(tst_sharedclipboard)
set(on_xserver Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/on_xserver.py)
add_test(NAME sharedclipboard COMMAND ${on_xserver} $<TARGET_FILE:tst_sharedclipboard>)
add_test(NAME sharedclipboard_windowmanager
    COMMAND ${on_xserver} --window-manager openbox $<TARGET_FILE:tst_sharedclipboard>
)
add_executable(tst_clipboardwait tst_clipboardwait.cpp)
target_link_libraries(tst_clipboardwait
    PRIVATE wakaba_app wakaba_engine Alloy::wrapper PkgConfig::TESTGLIB PkgConfig::TESTXCB Qt6::Test
)
target_link_options(tst_clipboardwait PRIVATE -Wl,--wrap=eventfd)
wakaba_use_alloy_runtime(tst_clipboardwait)
add_test(NAME clipboardwait COMMAND ${on_xserver} $<TARGET_FILE:tst_clipboardwait>)
add_test(NAME clipboardwait_offscreen
    COMMAND ${on_xserver} $<TARGET_FILE:tst_clipboardwait> -platform offscreen
)
set_tests_properties(clipboardwait clipboardwait_offscreen sharedclipboard sharedclipboard_windowmanager PROPERTIES
    RUN_SERIAL ON
    SKIP_RETURN_CODE 77
    TIMEOUT 900
)

# The end of the user's session, which can come without a question or a warning.
qt_add_executable(endprobe endprobe.cpp)
target_link_libraries(endprobe PRIVATE wakaba_browserfortests Alloy::wrapper)
wakaba_use_alloy_runtime(endprobe)
add_test(NAME sessionend
    COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/test_sessionend.py $<TARGET_FILE:endprobe>
)
set_tests_properties(sessionend PROPERTIES RUN_SERIAL ON SKIP_RETURN_CODE 77 TIMEOUT 1200)

# The program itself. Closing its window needs a compositor that can be told to.
add_test(NAME program
    COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/test_program.py $<TARGET_FILE:wakaba>
)
set_tests_properties(program PROPERTIES
    RUN_SERIAL ON
    SKIP_RETURN_CODE 77
    TIMEOUT 600
)

# Quitting it with real keys.
add_test(NAME uinputkeys
    COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/test_uinputkeys.py
)
add_test(NAME quit
    COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/test_quit.py $<TARGET_FILE:wakaba>
)
set_tests_properties(quit PROPERTIES
    RUN_SERIAL ON
    SKIP_RETURN_CODE 77
    TIMEOUT 300
)

# Password profiles with the real Alloy. The program has no screen of its own; the
# script starts it, serves the pages, and searches its files and its memory.
qt_add_executable(profileprobe profileprobe.cpp)
target_link_libraries(profileprobe PRIVATE wakaba_engine Alloy::wrapper Qt6::Quick)
wakaba_use_alloy_runtime(profileprobe)
qt_add_executable(tst_recordspages tst_recordspages.cpp)
target_link_libraries(tst_recordspages PRIVATE wakaba_browserfortests wakaba_window
    wakaba_windowplugin Alloy::wrapper)
qt_add_resources(tst_recordspages recordspages PREFIX / FILES RecordsWindow.qml)
wakaba_use_alloy_runtime(tst_recordspages)
add_test(NAME recordspages COMMAND Python3::Interpreter -B
    ${CMAKE_CURRENT_SOURCE_DIR}/on_xserver.py $<TARGET_FILE:tst_recordspages>)
set_tests_properties(recordspages PROPERTIES RUN_SERIAL ON TIMEOUT 300
    ENVIRONMENT "QT_QUICK_BACKEND=software")
add_test(NAME systemlocks COMMAND Python3::Interpreter -B
    ${CMAKE_CURRENT_SOURCE_DIR}/test_systemlocks.py $<TARGET_FILE:tst_recordspages>)
set_tests_properties(systemlocks PROPERTIES RUN_SERIAL ON TIMEOUT 600 SKIP_RETURN_CODE 77
    ENVIRONMENT "QT_QUICK_BACKEND=software")
add_test(NAME profiles
    COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/test_profiles.py $<TARGET_FILE:profileprobe>
)
set_tests_properties(profiles PROPERTIES RUN_SERIAL ON SKIP_RETURN_CODE 77 TIMEOUT 2400)

# The window of the program with the real Alloy and any kind of context. The scripts give
# it a network of its own, with names that lead back to them, so nobody else is contacted.
add_test(NAME installedlists
    COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/test_installedlists.py
)
qt_add_executable(windowprobe windowprobe.cpp)
target_include_directories(windowprobe PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(windowprobe PRIVATE wakaba_browserfortests Alloy::wrapper)
wakaba_use_alloy_runtime(windowprobe)
foreach(name IN ITEMS contexts lists)
    add_test(NAME ${name}
        COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/test_${name}.py $<TARGET_FILE:windowprobe>
    )
    set_tests_properties(${name} PROPERTIES RUN_SERIAL ON SKIP_RETURN_CODE 77 TIMEOUT 1800)
endforeach()

# What is open in the windows, and when it closes, with everything but the encryption.
foreach(name IN ITEMS entryclosing forgetting profileholders)
    add_executable(tst_${name} tst_${name}.cpp fakeprogram.h)
    target_link_libraries(tst_${name}
        PRIVATE wakaba_app wakaba_engine Alloy::wrapper Qt6::Test wakaba_fakes wakaba_fakesplugin
    )
    wakaba_use_alloy_runtime(tst_${name})
    add_test(NAME ${name} COMMAND tst_${name})
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endforeach()

qt_add_executable(tst_entrycontexts tst_entrycontexts.cpp)
target_include_directories(tst_entrycontexts PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(tst_entrycontexts PRIVATE wakaba_browserfortests Alloy::wrapper)
wakaba_use_alloy_runtime(tst_entrycontexts)
add_test(NAME entrycontexts COMMAND tst_entrycontexts)
set_tests_properties(entrycontexts PROPERTIES RUN_SERIAL ON TIMEOUT 600)
