#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Ensio Bitti
set -e

build_path=${1:-build}
elfboi="${build_path}/bin/elfboi -q -E"
tmp_file="/tmp/random.txt"

passed=0
skipped=0
failed=0

tests=( \
    "@@RUN_CMD@@ $(command -v ls) -la /usr/" \
    "@@RUN_CMD@@ $(command -v ls) -la /fakepath/some/where" \
    "@@RUN_CMD@@ $(command -v readelf) -h ${build_path}/tests/fixture_test" \
    "@@RUN_CMD@@ $(command -v vim) --version" \
    "sh -c 'out=\$(mktemp) && @@RUN_CMD@@ $(command -v vim) -es -u NONE -c \"normal ihello from vim\" -c \"wq\" \$out && cat \$out' " \
    "@@RUN_CMD@@ $(command -v sort) --parallel=4 $tmp_file" \
    "@@RUN_CMD@@ ${build_path}/tests/fixture_test_dt_relr" \
    "@@RUN_CMD@@ $(type -P true)" \
    "@@RUN_CMD@@ $(type -P false)" \
    "@@RUN_CMD@@ ${build_path}/tests/fixture_test_rpath_ok" \
    "@@RUN_CMD@@ ${build_path}/tests/fixture_test_runpath_ok" \
    "@@RUN_CMD@@ $(command -v sha256sum) ${build_path}/bin/elfboi" \
    "@@RUN_CMD@@ $(command -v bash) -c 'echo hi | wc -l'" \
    "@@RUN_CMD@@ $(command -v date) -u -d @0" \
    )

seq 1000000 | shuf > ${tmp_file}

for i in "${tests[@]}"; do
    ref_cmd=${i//@@RUN_CMD@@/}

    elf_cmd=${i//@@RUN_CMD@@/$elfboi}

    result_ref=0
    eval "env -i $ref_cmd </dev/null >/tmp/stdout_ref.txt 2>/tmp/stderr_ref.txt" || result_ref=$?

    result_dut=0
    eval "env -i $elf_cmd </dev/null >/tmp/stdout_dut.txt 2>/tmp/stderr_dut.txt" || result_dut=$?

    if [ "$result_ref" -eq "$result_dut" ] && "$(command -v cmp)" -s "/tmp/stdout_ref.txt" "/tmp/stdout_dut.txt"; then
        echo "${i//@@RUN_CMD@@/PASSED: }" | grep -o 'PASSED:.*'
        rm /tmp/stdout_ref.txt /tmp/stdout_dut.txt /tmp/stderr_ref.txt /tmp/stderr_dut.txt
        passed=$((passed + 1))
    else
        echo "${i//@@RUN_CMD@@/FAILED: }" | grep -o 'FAILED:.*'
        failed=$((failed + 1))
        mv /tmp/stdout_ref.txt /tmp/failed${failed}_stdout_ref.txt
        mv /tmp/stdout_dut.txt /tmp/failed${failed}_stdout_dut.txt
        mv /tmp/stderr_ref.txt /tmp/failed${failed}_stderr_ref.txt
        mv /tmp/stderr_dut.txt /tmp/failed${failed}_stderr_dut.txt
    fi
done

rm "${tmp_file}"

echo -e "\u03A3 PASSED = ${passed}, FAILED = ${failed}, SKIPPED = NEVER GONNA SKIP"

[ "${failed}" -eq 0 ]
