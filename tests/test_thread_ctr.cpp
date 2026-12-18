// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Ensio Bitti
#include <atomic>
#include <print>
#include <thread>
#include <vector>

std::atomic_int g_counter = 0;

void adder() {
    int counter = 0;
    for (auto idx{0}; idx < 1000; idx++) {
        g_counter++;
        counter++;
    }

    std::println("@{}", counter);
}

int main(void) {
    std::vector<std::thread> thrds;

    for (auto idx{0}; idx < 10; idx++) {
        thrds.emplace_back(adder);
    }

    for (auto& th : thrds) {
        th.join();
    }

    std::println("g_counter = {}", g_counter.load());

    return 0;
}
