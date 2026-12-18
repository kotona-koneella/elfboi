// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Ensio Bitti
#include <print>

#include <sys/mman.h>

int main(void) {
    void* ptr = mmap(nullptr, 64, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

    if (ptr == MAP_FAILED) {
        std::println("mmap() failed");
        return 1;
    }

    int ret = munmap(ptr, 64);

    if (ret == -1) {
        std::println("munmap() failed");
        return 1;
    }

    return 0;
}
