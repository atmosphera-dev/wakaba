# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

# Writes a header that says which commit is being built:
#   cmake -DSOURCE=<checkout> -DHEADER=<file> [-DCOMMIT=<commit>] -P Commit.cmake
# COMMIT is for sources that come without their history. The header is only touched when
# something else is in it.
if(NOT COMMIT)
    # Only looks: other git commands may be running.
    set(ENV{GIT_OPTIONAL_LOCKS} 0)
    # Empty at the top of a checkout. Below it, it would be the commit of something else
    # that Wakaba's source lies in.
    execute_process(COMMAND git -C "${SOURCE}" rev-parse --show-prefix
        OUTPUT_VARIABLE prefix OUTPUT_STRIP_TRAILING_WHITESPACE
        RESULT_VARIABLE failed ERROR_QUIET
    )
    if(failed EQUAL 0 AND prefix STREQUAL "")
        execute_process(
            COMMAND git -C "${SOURCE}" describe --always --exclude=* --abbrev=10 --dirty=+
            OUTPUT_VARIABLE COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET
        )
    endif()
endif()
file(CONFIGURE OUTPUT "${HEADER}" CONTENT "#define WAKABA_COMMIT \"${COMMIT}\"\n" @ONLY)
