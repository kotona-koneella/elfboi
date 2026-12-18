// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Ensio Bitti
#include <stdio.h>

__attribute__((destructor))
void fini(void) {
    printf("%s()\n", __func__);
}

void pre_init(int argc, char** argv, char** envp) {
    (void)argc;
    (void)argv;
    (void)envp;
    printf("%s()\n", __func__);
}

__attribute__((section(".preinit_array"), used))
static void (*pre_init_ptr)(int, char**, char**) = pre_init;

__attribute__((constructor))
void init(void) {
    printf("%s()\n", __func__);
}

void dt_init(void) {
    printf("%s()\n", __func__);
}

void dt_fini(void) {
    printf("%s()\n", __func__);
}

int main(void) {
    printf("%s()\n", __func__);

    return 0;
}
