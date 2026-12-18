// SPDX-License-Identifier: CC0-1.0
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include <sys/types.h>

static uintptr_t g_target_addr = 0;


namespace {
    ssize_t hook_function(int fd, const void* buf, size_t count) {
        std::vector<std::string> banned = { "fuck", "shit", "cunt", "bitch", "cock", "dick", "bastard" };
        if ((fd == 1) && (count != 0)) {
            std::string text(static_cast<const char*>(buf), count);

            for (const auto& pattern : banned) {
                size_t old_idx = 0;

                while(old_idx != text.npos) {
                    size_t new_idx = text.find(pattern, old_idx);

                    if (new_idx == text.npos) { break; }
                    if (pattern.size() > 2) { std::fill(text.begin() + new_idx + 2, text.begin() + new_idx + pattern.size(), '*'); }

                    old_idx = ++new_idx;
                }
            }

            return reinterpret_cast<ssize_t(*)(int, const void*, size_t)>(g_target_addr)(fd, text.data(), count);
        } else {
             return reinterpret_cast<ssize_t(*)(int, const void*, size_t)>(g_target_addr)(fd, buf, count);
        }
    }
}


extern "C" {
    void* elfboi_init_hook(void* target_addr) {
        g_target_addr = reinterpret_cast<uintptr_t>(target_addr);

        return reinterpret_cast<void*>(&hook_function);
    }
}
