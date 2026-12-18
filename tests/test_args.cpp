// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Ensio Bitti
#include <print>
#include <unistd.h>
#include <getopt.h>

static const char* opts_s = "xyz:";

static struct option opts_l[] = {
    {   "foo", 0, nullptr, 'x' },
    {    "bar", 0, nullptr, 'y' },
    {    "baz", 1, nullptr, 'z' },
    { 0, 0, 0, 0 }
};

int main(int argc, char** argv) {

    while(1) {
        int opt = getopt_long(argc, argv, opts_s, opts_l, nullptr);

        if (opt == -1) {
            break;
        }
    }

    for (int idx = optind; idx < argc; idx++) {
        std::println("{}", argv[idx]);
    }

    std::println("optind = {}" , optind);

    return 0;
}
