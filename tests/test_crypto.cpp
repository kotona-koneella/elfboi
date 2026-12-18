// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Ensio Bitti
#include <cstring>
#include <print>

#include <openssl/evp.h>

void encrypt_text() {
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    EVP_EncryptInit_ex(ctx, EVP_aes_256_cbc(), nullptr,
                        (unsigned char*)"12345678901234567890123456789012",
                        (unsigned char*)"1234567890123456");

    const char* plaintext = "Couple-Laugh-Arrangement-Held-Bus3";
    unsigned char ciphertext[128];
    int len = 0;

    EVP_EncryptUpdate(ctx, ciphertext, &len, (const unsigned char*)plaintext, strlen(plaintext));

    EVP_CIPHER_CTX_free(ctx);

    std::println("encryption done!");
}


int main(void) {
    encrypt_text();

    return 0;
}
