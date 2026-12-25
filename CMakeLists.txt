# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.25)

project(wakaba LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

if(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    add_compile_options(-Wall -Wextra -Werror)
endif()

include(CTest)

find_package(Qt6 REQUIRED COMPONENTS Core)

add_subdirectory(src/core)
add_subdirectory(src/local)
add_subdirectory(src/profiles)
add_subdirectory(src/ui)
add_subdirectory(src/window)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
