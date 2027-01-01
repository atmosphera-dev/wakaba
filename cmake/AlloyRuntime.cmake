# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

# Alloy looks for its data files next to the program and next to libcef.so. So
# programs are built into one directory that has links to all of the SDK's
# runtime files.
set(WAKABA_BIN_DIR "${CMAKE_BINARY_DIR}/bin")

file(MAKE_DIRECTORY "${WAKABA_BIN_DIR}")
file(GLOB alloy_runtime_files "${ALLOY_SDK_DIR}/lib/*")
foreach(runtime_file IN LISTS alloy_runtime_files)
    get_filename_component(name "${runtime_file}" NAME)
    file(CREATE_LINK "${runtime_file}" "${WAKABA_BIN_DIR}/${name}" SYMBOLIC)
endforeach()

# For every program that starts the engine.
function(wakaba_use_alloy_runtime target)
    set_target_properties(${target} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${WAKABA_BIN_DIR}"
        BUILD_RPATH "$ORIGIN"
    )
endfunction()
