// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Ensio Bitti
#include <csignal>
#include <print>
#include <fcntl.h>
#include <signal.h>

static int g_fd = 0;
volatile std::sig_atomic_t g_handled{false};

void handler(int) {
    g_handled = true;
}

__attribute__((constructor))
void setitup(void) {
    g_fd = open("/dev/null", O_RDONLY| O_CLOEXEC);

    if (g_fd == -1) {
        exit(1);
    }

    std::signal(SIGINT, handler);
}

int main(void) {
    int ret = fcntl(g_fd, F_GETFD);
    if (ret == -1) {
        return 1;
    }

    struct sigaction sig;

    if (sigaction(SIGINT, nullptr, &sig) == -1) {
        return 1;
    } else {
        if (&handler != sig.sa_handler) {
            std::println("{:#x} vs {:#x}", reinterpret_cast<uintptr_t>(&handler), reinterpret_cast<uintptr_t>(sig.sa_handler));
            return 2;
        }
    }

    std::raise(SIGINT);

    if (g_handled) { return 0; }
    else { return 3; }
}
