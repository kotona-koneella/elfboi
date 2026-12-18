// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Ensio Bitti
#include <iostream>
#include <unistd.h>

int main(void) {
    int pid = getpid();

    std::cout << "pid = " << pid << "\n";

    return 0;
}
