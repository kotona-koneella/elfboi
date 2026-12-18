// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Ensio Bitti
#include <print>
#include <sys/prctl.h>

int main(void) {
    char buf[16];

    int ret = prctl(PR_GET_NAME, buf);

    if (ret != -1) { std::println("comm = {}", buf); }
    else { return 1; }


    return 0;
}
