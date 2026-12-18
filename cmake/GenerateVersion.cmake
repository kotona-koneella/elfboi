# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Ensio Bitti
execute_process(
    COMMAND git describe --tags --always --dirty
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    OUTPUT_VARIABLE GIT_VERSION
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
)
if (NOT GIT_VERSION)
    set(GIT_VERSION "v0.4.0")
endif()

string(TIMESTAMP BUILD_DATE "%d-%m-%Y" UTC)

configure_file(${SRC} ${DST} @ONLY)
