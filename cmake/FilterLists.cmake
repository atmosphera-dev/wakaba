# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

# Wakaba looks for its filter lists in wakaba-lists/ next to the program, and only uses
# those that pins.json names. Sets WAKABA_LISTS_CHECKSUM, which is how it knows them.
set(pins "${PROJECT_SOURCE_DIR}/pins.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${pins}")
file(READ "${pins}" pins)
string(JSON last LENGTH "${pins}" dependencies)
math(EXPR last "${last} - 1")
foreach(index RANGE ${last})
    string(JSON name GET "${pins}" dependencies ${index} name)
    if(name STREQUAL "wakaba-lists")
        string(JSON WAKABA_LISTS_CHECKSUM GET "${pins}" dependencies ${index} sha256)
    endif()
endforeach()

set(lists_link "${WAKABA_BIN_DIR}/wakaba-lists")
if(WAKABA_LISTS_DIR)
    set(checksum "")
    if(EXISTS "${WAKABA_LISTS_DIR}/B2SUMS")
        file(SHA256 "${WAKABA_LISTS_DIR}/B2SUMS" checksum)
    endif()
    if(NOT checksum STREQUAL WAKABA_LISTS_CHECKSUM)
        message(FATAL_ERROR
            "WAKABA_LISTS_DIR has to be the filter lists that pins.json names; "
            "run tools/fetch_deps.py")
    endif()
    file(CREATE_LINK "${WAKABA_LISTS_DIR}" "${lists_link}" SYMBOLIC)
else()
    message(STATUS "No WAKABA_LISTS_DIR: this Wakaba will not block ads and trackers, and say so")
    file(REMOVE "${lists_link}")
endif()
