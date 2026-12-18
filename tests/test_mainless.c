// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Ensio Bitti
#include <stdio.h>
#include <unistd.h>

void _start(void) {
    puts("test");
    fflush(stdout);
    _exit(0);
}
