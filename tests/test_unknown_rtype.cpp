// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Ensio Bitti
#include <stdlib.h>

namespace {
    thread_local size_t g_value = 777;
}

extern "C" {
    size_t func(void) {
        return g_value;
    }
}
