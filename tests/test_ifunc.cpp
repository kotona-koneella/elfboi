// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Ensio Bitti
#include <print>

extern "C" {
    __attribute__((ifunc ("resolver")))
    void func(void);

    void func_impl(void) { std::println("{}", __func__); }

    extern void (*resolver(void)) (void) { return func_impl; }
}

int main(void) {
    std::println("{}", __func__);

    func();

    return 0;
}
