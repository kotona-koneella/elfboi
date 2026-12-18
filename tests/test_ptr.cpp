// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Ensio Bitti
#include <array>
#include <print>

constexpr std::size_t n_ptr = 250;
int ptr[n_ptr];

consteval std::array<int*, n_ptr> create_ptr() {
    std::array<int*, n_ptr> out{};
    for (std::size_t x = 0; x < n_ptr; x++) {
        if (x % 3 != 1) { out[x] = &ptr[x]; }
    }

    return out;
}

constinit std::array<int*, n_ptr> foo = create_ptr();

int main(void) {
    bool failed{false};

    for (std::size_t x = 0; x < n_ptr; x++) {
        if (x % 3 != 1) {
            if (foo[x] != &ptr[x]) {
                std::println("FAILURE ({})", x);
                failed = true;
            }
        } else {
            if (foo[x] != nullptr) {
                std::println("FAILURE ({})", x);
                failed = true;
            }
        }
    }

    if (!failed) { std::println("SUCCESS"); };

    return failed;
}
