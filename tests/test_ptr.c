// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Ensio Bitti
#include <stdio.h>

const char* g_strings[] = {"zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine"};

int f0(void) { return 0; }
int f1(void) { return 1; }
int f2(void) { return 2; }
int f3(void) { return 3; }
int f4(void) { return 4; }
int f5(void) { return 5; }
int f6(void) { return 6; }
int f7(void) { return 7; }
int f8(void) { return 8; }
int f9(void) { return 9; }

int main(void) {

    for (int idx = 0; idx < 10; idx++) {
        puts(g_strings[idx]);
    }

    int (*fptr[])(void) = { f0, f1, f2, f3, f4, f5, f6, f7, f8, f9 };

    for (int idx = 0; idx < 10; idx++) {
        printf("%d\n", fptr[idx]());
    }

    return 0;
}
