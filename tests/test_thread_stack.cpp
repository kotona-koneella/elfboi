// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Ensio Bitti
#include <cstdint>
#include <cstdlib>
#include <print>
#include <pthread.h>


int main() {
    pthread_attr_t attr;

    void* addr = nullptr;
    size_t ssize = 0;

    int ret = pthread_getattr_np(pthread_self(), &attr);
    if (ret != 0) {
        std::println("pthread_getattr_np() failed");
        return 1;
    }
    ret = pthread_attr_getstack(&attr, &addr, &ssize);
    if (ret != 0) {
        std::println("pthread_attr_getstack() failed");
        return 1;
    }

    bool in_range = ((reinterpret_cast<uintptr_t>(addr) <= reinterpret_cast<uintptr_t>(&ret)) && (reinterpret_cast<uintptr_t>(&ret) < (reinterpret_cast<uintptr_t>(addr)) + ssize)) ? true : false;

    if (!in_range) {
        std::println("stack limits: {:#0x} {:#0x}, local variable {:#0x}", reinterpret_cast<uintptr_t>(addr), reinterpret_cast<uintptr_t>(addr) + ssize, reinterpret_cast<uintptr_t>(&ret));
    }

    return !in_range;
}
