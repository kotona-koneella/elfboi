// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Ensio Bitti
#pragma once

#include <cstddef>
#include <cstdint>
#include <print>
#include <format>
#include <utility>
#include <unistd.h>

namespace output {
    inline bool quiet{false};

    inline bool colorterm{true};

    enum class msg_type : uint8_t { EB_SYS = 0, EB_INFO = 1, EB_ERROR = 2, EB_WARN = 3, EB_DEBUG = 4 };

    template <class... types>
    void msg(msg_type type, std::format_string<types...> fmt, types&&... args) {
        if (quiet && type != msg_type::EB_ERROR) { return; }

        switch(type) {
            case msg_type::EB_SYS:
                if (isatty(STDERR_FILENO) && colorterm) {
                    std::print(stderr, "\033[31m<\033[0m:-) ");
                } else {
                    std::print(stderr, "<:-) ");
                }
                break;
            case msg_type::EB_ERROR:
                std::print(stderr, "ERROR: ");
                break;
            case msg_type::EB_DEBUG:
                std::print(stderr, "DEBUG: ");
                break;
            case msg_type::EB_WARN:
                std::print(stderr, "WARNING: ");
                [[fallthrough]];
            case msg_type::EB_INFO:
                break;
        }

        std::println(stderr, fmt, std::forward<types>(args)...);
    }
}
