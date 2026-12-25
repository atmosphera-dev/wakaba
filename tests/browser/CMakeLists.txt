# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

# Tests of single parts of the browser. They show no window.
function(wakaba_add_browser_test module)
    add_executable(tst_${module} tst_${module}.cpp)
    target_link_libraries(tst_${module}
        PRIVATE wakaba_engine Alloy::wrapper Qt6::Test
    )
    wakaba_use_alloy_runtime(tst_${module})
    add_test(NAME ${module} COMMAND tst_${module})
    set_tests_properties(${module} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

wakaba_add_browser_test(engine)
wakaba_add_browser_test(inputmapping)
wakaba_add_browser_test(messagepump)
wakaba_add_browser_test(platform)
wakaba_add_browser_test(pumpschedule)
