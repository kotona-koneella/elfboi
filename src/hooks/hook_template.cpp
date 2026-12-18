// SPDX-License-Identifier: CC0-1.0
#include <cstddef>
#include <cstdint>
#include <sys/types.h>

static uintptr_t g_target_addr = 0;


namespace {
    void* hook_function(void* addr, size_t length, int prot, int flags, int fd, off_t offset) {
        // your code here
        return reinterpret_cast<void*(*)(void*, size_t, int, int, int, off_t)>(g_target_addr)(addr, length, prot, flags, fd, offset);
    }
}


extern "C" {
    void* elfboi_init_hook(void* target_addr) {
        g_target_addr = reinterpret_cast<uintptr_t>(target_addr);

        return reinterpret_cast<void*>(&hook_function);
    }
}
