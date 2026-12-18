// SPDX-License-Identifier: CC0-1.0
#include <cstdint>
#include <print>

static uintptr_t g_target_addr = 0;


namespace {
    void hook_function(int status) {
        std::println("Exiting via external hook ({}).", status);
        // your code here
        return reinterpret_cast<void(*)(int)>(g_target_addr)(status);
    }
}


extern "C" {
    void* elfboi_init_hook(void* target_addr) {
        g_target_addr = reinterpret_cast<uintptr_t>(target_addr);

        return reinterpret_cast<void*>(&hook_function);
    }
}
