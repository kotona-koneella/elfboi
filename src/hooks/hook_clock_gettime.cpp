// SPDX-License-Identifier: CC0-1.0
#include <cstdint>
#include <time.h>

static uintptr_t g_target_addr = 0;


namespace {
    int hook_function(clockid_t clockid, struct timespec* tp) {

        int ret = reinterpret_cast<int(*)(clockid_t, struct timespec*)>(g_target_addr)(clockid, tp);
        if (!ret) {
            tp->tv_sec = 1798156740;    // Dec 24, 2026 at 11:59:00 PM
        }

        return ret;
    }
}


extern "C" {
    void* elfboi_init_hook(void* target_addr) {
        g_target_addr = reinterpret_cast<uintptr_t>(target_addr);

        return reinterpret_cast<void*>(&hook_function);
    }
}
