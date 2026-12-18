// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Ensio Bitti
#include <print>
#include <stdexcept>


void func() {
    throw std::logic_error("illogical operation!");;
}


int main() {
    try {
        func();
    } catch (const std::exception& ex) {
        std::println("caught {}", ex.what());
    }

    return 0;
}
