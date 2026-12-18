// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Ensio Bitti
#include <print>
#include <cstdint>
#include <elf.h>
#include <sys/auxv.h>

extern "C" const Elf64_Ehdr __ehdr_start;

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;


    auto execfn = getauxval(AT_EXECFN);
    auto phdr = getauxval(AT_PHDR);

    if (execfn != reinterpret_cast<uintptr_t>(argv[0])) { return 1;
    }
    if ((reinterpret_cast<uintptr_t>(&__ehdr_start) + __ehdr_start.e_phoff) != phdr) { return 2; }

    return 0;
}
