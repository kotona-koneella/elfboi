// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Ensio Bitti
#include <print>

struct g_test {
    g_test() {
            bar = 777;
            std::println("g_test()");
        }

    int bar = 0;
};

__attribute__((constructor))
void hello() {
    std::println("hello()");
}

g_test foo;

int main(void) {
    std::println("main()");
    std::println("g_test = {}", foo.bar);

    return 0;
}
