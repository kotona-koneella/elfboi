// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Ensio Bitti
#include <cstdint>
#include <print>
#include <thread>

thread_local intptr_t g_counter = -69;

void incrementor(size_t count, size_t id) {
    for (uintptr_t x = 0; x < count; x++) {
        g_counter++;
    }

    std::println("{} finished counting {}!\t[ {}, {}]", id, g_counter, static_cast<void*>(&g_counter), __builtin_thread_pointer());
}

int main(void) {
    std::thread one(incrementor, 5000, 0), two(incrementor, 5000, 1), three(incrementor, 5000, 2);

    one.join();
    two.join();
    three.join();

    std::println("GLOBAL COUNTER = {}", g_counter);

    return 0;
}
