// SPDX-License-Identifier: CC0-1.0
#include <cstdint>
#include <print>
#include <openssl/evp.h>
#include <string_view>

static uintptr_t g_target_addr = 0;


namespace {
    int hook_function(EVP_CIPHER_CTX* ctx, unsigned char* out, int* out1, const unsigned char* in, int in1) {
        // your code here
        if (in1 > 0) { std::println("CLEARTEXT = {}", std::string_view(reinterpret_cast<const char*>(in), in1)); }

        return reinterpret_cast<int(*)(EVP_CIPHER_CTX*, unsigned char*, int*, const unsigned char*, int )>(g_target_addr)(ctx, out, out1, in, in1);
    }
}


extern "C" {
    void* elfboi_init_hook(void* target_addr) {
        g_target_addr = reinterpret_cast<uintptr_t>(target_addr);

        return reinterpret_cast<void*>(&hook_function);
    }
}
