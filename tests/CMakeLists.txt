# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(Qt6 REQUIRED COMPONENTS Test)

function(wakaba_add_test module)
    add_executable(tst_${module} tst_${module}.cpp)
    target_link_libraries(tst_${module} PRIVATE wakaba_core Qt6::Test)
    add_test(NAME ${module} COMMAND tst_${module})
endfunction()

wakaba_add_test(browsingmode)
