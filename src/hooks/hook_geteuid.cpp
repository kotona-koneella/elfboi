// SPDX-License-Identifier: CC0-1.0
#include <cstdint>
#include <unistd.h>

static uintptr_t g_target_addr = 0;


namespace {
    uid_t hook_function() {
        // your code here
        return 0;
    }
}


extern "C" {
    void* elfboi_init_hook(void* target_addr) {
        g_target_addr = reinterpret_cast<uintptr_t>(target_addr);

        return reinterpret_cast<void*>(&hook_function);
    }
}
