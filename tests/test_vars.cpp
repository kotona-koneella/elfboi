// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Ensio Bitti
#include <print>

extern char* program_invocation_name;
extern char* program_invocation_short_name;

int main(int argc, char** argv) {

    (void)argc;

    size_t idx = 0;
    std::println("--- ARGV ---");
    while(argv[idx] != 0) {
        std::println("argv[{}] = {}", idx, argv[idx]);
        idx++;
    }


    idx = 0;
    extern char** environ;
    std::println("\n--- ENVP ---");
    while(environ[idx] != 0) {
        std::println("envp[{}] = {}", idx, environ[idx]);
        idx++;
    }

    std::println("\n--- OTHER ---");
    std::println("program_invocation_name = {}", program_invocation_name);
    std::println("program_invocation_short_name = {}", program_invocation_short_name);
    return 0;
}
