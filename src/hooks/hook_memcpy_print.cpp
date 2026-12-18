// SPDX-License-Identifier: CC0-1.0
#include <cstddef>
#include <cstdint>
#include <print>

static uintptr_t g_target_addr = 0;


namespace {
    void* hook_function(void* dest, const void* src, size_t count ) {
            std::println(">>> COPYING {} bytes {:#018x} -> {:#018x} <<<", count, reinterpret_cast<uintptr_t>(src), reinterpret_cast<uintptr_t>(dest));
        // your code here
        return reinterpret_cast<void*(*)(void*, const void*, size_t)>(g_target_addr)(dest, src, count);
    }
}


extern "C" {
    void* elfboi_init_hook(void* target_addr) {
        g_target_addr = reinterpret_cast<uintptr_t>(target_addr);

        return reinterpret_cast<void*>(&hook_function);
    }
}
