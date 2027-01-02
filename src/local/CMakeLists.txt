# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

qt_add_library(wakaba_local STATIC localpage.cpp localpage.h)
target_include_directories(wakaba_local PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(wakaba_local PUBLIC Qt6::Core)

set(fonts WakabaMono WakabaSans WakabaSerif)
foreach(font IN LISTS fonts)
    set_source_files_properties(../ui/fonts/${font}.ttf PROPERTIES
        QT_RESOURCE_ALIAS fonts/${font}.ttf
    )
    list(APPEND font_files ../ui/fonts/${font}.ttf)
endforeach()
set(mark "${PROJECT_SOURCE_DIR}/assets/logo/wakaba_mark.svg")
set_source_files_properties("${mark}" PROPERTIES QT_RESOURCE_ALIAS wakaba_mark.svg)
qt_add_resources(wakaba_local wakaba_local_pages
    PREFIX /wakaba/local
    FILES
        pages/blocked.html
        pages/damaged.html
        pages/no-answer.html
        pages/no-such-place.html
        pages/not-an-address.html
        pages/not-safe.html
        pages/start.html
        pages/stopped.html
        pages/style.css
        "${mark}"
        ${font_files}
)
