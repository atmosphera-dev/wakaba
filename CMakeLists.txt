# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.25)

# The one place that has the version.
project(wakaba VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(ALLOY_SDK_DIR "" CACHE PATH "The extracted Alloy SDK, as printed by tools/fetch_deps.py")
if(ALLOY_SDK_DIR)
    option(WAKABA_BUILD_BROWSER "Build the browser and not only the core logic" ON)
else()
    option(WAKABA_BUILD_BROWSER "Build the browser and not only the core logic" OFF)
endif()

set(WAKABA_LISTS_DIR "" CACHE PATH "The filter lists, as printed by tools/fetch_deps.py")

option(WAKABA_BUILD_UI "Build the look of the window and not only the core logic" ON)
if(WAKABA_BUILD_BROWSER AND NOT WAKABA_BUILD_UI)
    message(FATAL_ERROR "The browser needs WAKABA_BUILD_UI")
endif()

# Comes before our own compiler settings, which are not meant for it.
if(WAKABA_BUILD_BROWSER)
    if(NOT EXISTS "${ALLOY_SDK_DIR}/VERSION.json")
        message(FATAL_ERROR "The browser needs ALLOY_SDK_DIR to be the extracted Alloy SDK")
    endif()
    add_subdirectory("${ALLOY_SDK_DIR}" alloy-sdk EXCLUDE_FROM_ALL SYSTEM)
endif()

set(CMAKE_AUTOMOC ON)

if(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    add_compile_options(-Wall -Wextra -Werror)
endif()

include(CTest)

find_package(Qt6 REQUIRED COMPONENTS Core)

add_subdirectory(src/core)
add_subdirectory(src/local)
add_subdirectory(src/page)
if(WAKABA_BUILD_UI)
    add_subdirectory(src/profiles)
    add_subdirectory(src/thirdparty/interactive)
    add_subdirectory(src/ui)
    add_subdirectory(src/window)
endif()

if(WAKABA_BUILD_BROWSER)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Gui Qml Quick)
    qt_policy(SET QTP0001 NEW)
    qt_policy(SET QTP0004 NEW)
    include(cmake/AlloyRuntime.cmake)
    include(cmake/FilterLists.cmake)
    add_subdirectory(src/engine)
    add_subdirectory(src/app)
endif()

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
