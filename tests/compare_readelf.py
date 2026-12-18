# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Ensio Bitti
#!/usr/bin/env python3
import signal
signal.signal(signal.SIGPIPE, signal.SIG_DFL)

import subprocess, sys

elfboi_bin, reference_script, target = sys.argv[1], sys.argv[2], sys.argv[3]


def run(cmd):
    try:
        return subprocess.run(cmd, capture_output=True, text=True, check=True).stdout
    except subprocess.CalledProcessError as e:
        print(f"command failed: {' '.join(cmd)}", file=sys.stderr)
        print(e.stderr, file=sys.stderr)
        sys.exit(e.returncode)


got = run([elfboi_bin, target])
want = run([sys.executable, reference_script, target])

got_lines, want_lines = sorted(got.splitlines()), sorted(want.splitlines())
if got_lines != want_lines:
    print("MISMATCH")
    only_in_elfboi = set(got_lines) - set(want_lines)
    only_in_reference = set(want_lines) - set(got_lines)
    for line in sorted(only_in_elfboi):
        print(f"  elfboi only: {line}")
    for line in sorted(only_in_reference):
        print(f"  reference only: {line}")
    sys.exit(1)

print(f"OK: {len(got_lines)} fields matched")
