// SPDX-License-Identifier: CC0-1.0
#include <cstddef>
#include <cstdint>
#include <print>
#include <string>
#include <sys/mman.h>

static uintptr_t g_target_addr;


namespace {
    std::string decode_prot(int prot) {
        std::string foo{};

        if (prot & PROT_READ) { foo += "R"; }
        if (prot & PROT_WRITE) { foo += "W"; }
        if (prot & PROT_EXEC) { foo += "X"; }

        return foo;
    }


    void* hook_function(void* addr, size_t length, int prot, int flags, int fd, off_t offset) {
        std::println(">>> hello from {} <<<", __func__);
        std::println("MMAP(): addr = {:#018x}, length = {:#x}, prot = {}, flags = {}", reinterpret_cast<uintptr_t>(addr), length, decode_prot(prot), flags);

        return reinterpret_cast<void*(*)(void*, size_t, int, int, int, off_t)>(g_target_addr)(addr, length, prot, flags, fd, offset);
    }
}


extern "C" {
    void* elfboi_init_hook(void* target_addr) {
        g_target_addr = reinterpret_cast<uintptr_t>(target_addr);

        return reinterpret_cast<void*>(&hook_function);
    }
}
