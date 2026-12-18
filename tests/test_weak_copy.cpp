// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Ensio Bitti
#include <print>

extern int weak_thing __attribute__((weak));

int main(void) {
    std::println("value = {}", weak_thing);

    return 0;
}
