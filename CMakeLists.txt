# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Ensio Bitti
cmake_minimum_required(VERSION 3.20)
project(elfboi)
if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
add_compile_options(-Wall -Wextra -Werror -Wpedantic)
add_library(elfboi_opts INTERFACE)
target_compile_options(elfboi_opts INTERFACE $<$<CXX_COMPILER_ID:Clang>:-stdlib=libc++> $<$<CONFIG:Debug>:-fsanitize=address,undefined>)
target_link_options(elfboi_opts INTERFACE $<$<CXX_COMPILER_ID:Clang>:-stdlib=libc++> $<$<CONFIG:Debug>:-fsanitize=address,undefined>)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
option(ELFBOI_TIDY "build elfboi with clang-tidy" OFF)


find_program(LLD ld.lld)
find_program(MOLD mold)
find_package(OpenSSL COMPONENTS Crypto)
find_package(Python3 COMPONENTS Interpreter)
if (Python3_FOUND)
    execute_process(COMMAND ${Python3_EXECUTABLE} -c "import elftools" RESULT_VARIABLE PYELFTOOLS_MISSING ERROR_QUIET)
endif()

if(MOLD)
    add_link_options(-fuse-ld=mold)
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

add_executable(elfboi src/elfboi.cpp src/elf_file.cpp)
if(ELFBOI_TIDY)
    set_target_properties(elfboi PROPERTIES CXX_CLANG_TIDY "clang-tidy")
endif()

add_custom_target(version_header
    COMMAND ${CMAKE_COMMAND}
        -DCMAKE_CURRENT_SOURCE_DIR=${CMAKE_SOURCE_DIR}
        -DSRC=${CMAKE_SOURCE_DIR}/src/version.hpp.in
        -DDST=${CMAKE_BINARY_DIR}/version.hpp
        -P ${CMAKE_SOURCE_DIR}/cmake/GenerateVersion.cmake
    BYPRODUCTS ${CMAKE_BINARY_DIR}/version.hpp
    COMMENT "generating version"
)
add_dependencies(elfboi version_header)
target_include_directories(elfboi PRIVATE ${CMAKE_BINARY_DIR})

##### FUNCTIONS #####
function(strip_headers)
    foreach(fixture IN LISTS ARGV)
        add_custom_command(TARGET ${fixture} POST_BUILD COMMAND ${CMAKE_OBJCOPY} --strip-sections $<TARGET_FILE:${fixture}> ${CMAKE_BINARY_DIR}/tests/${fixture}__headless BYPRODUCTS ${CMAKE_BINARY_DIR}/tests/${fixture}__headless)
        add_executable(${fixture}__headless IMPORTED)
        set_property(TARGET ${fixture}__headless PROPERTY IMPORTED_LOCATION ${CMAKE_BINARY_DIR}/tests/${fixture}__headless)
    endforeach()
endfunction()

function(patch_fixture target)
    string(JOIN "&&" steps ${ARGN})
    add_custom_command(TARGET ${target} POST_BUILD 
        COMMAND sh -c "${steps}" sh $<TARGET_FILE:${target}>
        VERBATIM
    )
endfunction()

function(patch_dt_hash target adj)
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND sh -c [=[f="$1"; h=$(( $(readelf -dW "$f" | awk '/ \(HASH\)/ {print $NF}') )); end=$(readelf -lW "$f" | while read t o v p fs rest; do [ "$t" = LOAD ] || continue; if [ "$h" -ge $((v)) ] && [ "$h" -lt $((v + fs)) ]; then echo $((v + fs)); fi; done); nb=$(od -An -tu4 -j"$h" -N4 "$f"); n=$(( (end - h - 8) / 4 - nb + $2 )); printf "$(printf '\\%03o\\%03o\\%03o\\%03o' $((n & 255)) $(((n >> 8) & 255)) $(((n >> 16) & 255)) $(((n >> 24) & 255)))" | dd of="$f" bs=1 seek=$((h + 4)) conv=notrunc status=none]=] sh $<TARGET_FILE:${target}> ${adj}
        VERBATIM
    )
endfunction()

target_link_libraries(elfboi PRIVATE elfboi_opts)

add_executable(elfdump src/elfdump.cpp src/elf_file.cpp)
target_link_libraries(elfdump PRIVATE elfboi_opts)

function(add_fixture name)
    cmake_parse_arguments(PARSE_ARGV 1 TEST "" "" "SOURCES;COMP_OPTS;LINK_OPTS;LINK_LIBS;PATCH;PROPS")
    add_executable(${name} ${TEST_SOURCES})
    target_compile_options(${name} PRIVATE ${TEST_COMP_OPTS})
    target_link_options(${name} PRIVATE ${TEST_LINK_OPTS})
    target_link_libraries(${name} PRIVATE ${TEST_LINK_LIBS})
    if (TEST_PROPS)
        set_target_properties(${name} PROPERTIES ${TEST_PROPS})
    endif()
    if (TEST_PATCH)
        patch_fixture(${name} ${TEST_PATCH})
    endif()
endfunction()

function(add_hook name)
    cmake_parse_arguments(PARSE_ARGV 1 HOOK "" "" "SOURCES;LINK_LIBS;PROPS")
    add_library(${name} SHARED ${HOOK_SOURCES})
    target_link_libraries(${name} PRIVATE elfboi_opts ${HOOK_LINK_LIBS})
    if (HOOK_PROPS)
        set_target_properties(${name} PROPERTIES PREFIX "" ${HOOK_PROPS})
    endif()
endfunction()


##### TESTS #####
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)

add_fixture(fixture_test SOURCES tests/test.cpp)
add_fixture(fixture_test_no_pie SOURCES tests/test.cpp COMP_OPTS -fno-pie LINK_OPTS -no-pie)
add_fixture(fixture_test_static SOURCES tests/test.cpp LINK_OPTS -static)
add_fixture(fixture_test_static_pie SOURCES tests/test.cpp LINK_OPTS -static-pie)
add_fixture(fixture_test_auxv SOURCES tests/test_auxv.cpp LINK_OPTS -static)
add_fixture(fixture_test_stripped SOURCES tests/test.cpp LINK_OPTS -s)
add_fixture(fixture_test__large_align SOURCES tests/test.cpp LINK_OPTS -z max-page-size=0x200000)
add_fixture(fixture_test_c SOURCES tests/test.c)
add_fixture(fixture_test_1bucket SOURCES tests/test_export.c LINK_OPTS -shared -Wl,--hash-style=gnu)
add_fixture(fixture_test_big_buckets SOURCES tests/test.c)
add_fixture(fixture_test_big_bloom SOURCES tests/test.c)
add_fixture(fixture_test_plt_only SOURCES tests/test_mainless.c LINK_OPTS -nostartfiles)
add_fixture(fixture_test_init SOURCES tests/test_init.c LINK_OPTS -Wl,-init=dt_init -Wl,-fini=dt_fini)
add_fixture(fixture_test_vars SOURCES tests/test_vars.cpp)
add_fixture(fixture_test_compare SOURCES tests/test_compare.cpp COMP_OPTS -O0)
add_fixture(fixture_test_constructor SOURCES tests/test_constructor.cpp)
add_fixture(fixture_test_thread_local SOURCES tests/test_thread_local.cpp)
add_fixture(fixture_test_dt_relr SOURCES tests/test_ptr.c LINK_OPTS -Wl,-z,pack-relative-relocs)
add_fixture(fixture_test_glob_ptr SOURCES tests/test_ptr.cpp LINK_OPTS -Wl,-z,pack-relative-relocs)
add_fixture(fixture_test_mmap SOURCES tests/test_mmap.cpp)
add_fixture(fixture_test_static_pie_relr SOURCES tests/test_ptr.c LINK_OPTS -static-pie -Wl,-z,pack-relative-relocs)
add_fixture(fixture_test_exit SOURCES tests/test_exit.cpp)
add_fixture(fixture_test_thread_start SOURCES tests/test_thread_ctr.cpp LINK_OPTS -lpthread)
add_fixture(fixture_test_thread_stack SOURCES tests/test_thread_stack.cpp LINK_OPTS -lpthread)
add_fixture(fixture_test_dt_hash SOURCES tests/test.cpp LINK_OPTS -Wl,--hash-style=sysv)
add_fixture(fixture_test_comm SOURCES tests/test_comm.cpp)
add_fixture(fixture_test_constructor_state SOURCES tests/test_constructor_mega.cpp)
add_fixture(fixture_test_leak_memory SOURCES tests/test_getpid.cpp COMP_OPTS -fno-pie LINK_OPTS -no-pie)
add_fixture(fixture_test_unknown_rtype SOURCES tests/test_unknown_rtype.cpp COMP_OPTS -O0 -fPIC LINK_OPTS -shared)
add_fixture(fixture_test_throw SOURCES tests/test_throw.cpp)
add_fixture(fixture_test_throw_static SOURCES tests/test_throw.cpp LINK_OPTS -static)
add_fixture(fixture_test_throw_static_pie SOURCES tests/test_throw.cpp LINK_OPTS -static-pie)

if (LLD)
    add_fixture(fixture_test_ifunc SOURCES tests/test_ifunc.cpp LINK_OPTS -fuse-ld=lld -Wl,--image-base=0x10000)
endif()

##### NEEDS PATCHING #####
add_fixture(fixture_test_dt_hash_fit SOURCES tests/test.cpp LINK_OPTS -Wl,--hash-style=sysv)
patch_dt_hash(fixture_test_dt_hash_fit 0)

add_fixture(fixture_test_dt_hash_long SOURCES tests/test.cpp LINK_OPTS -Wl,--hash-style=sysv)
patch_dt_hash(fixture_test_dt_hash_long 1)

add_fixture(fixture_test_args
    SOURCES tests/test_args.cpp
    COMP_OPTS $<$<CXX_COMPILER_ID:Clang>:-fdirect-access-external-data> $<$<CXX_COMPILER_ID:GNU>:-mdirect-extern-access>)

add_fixture(fixture_test_runpath_ok SOURCES tests/test_vars.cpp LINK_LIBS hook_mmap LINK_OPTS -Wl,--no-as-needed
    PROPS BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "$ORIGIN/../lib")

add_fixture(fixture_test_runpath_nok SOURCES tests/test_vars.cpp LINK_LIBS hook_mmap LINK_OPTS -Wl,-no-as-needed
    PROPS BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "/errorErorr")

add_fixture(fixture_test_runpath_kinda SOURCES tests/test_vars.cpp LINK_LIBS hook_mmap LINK_OPTS -Wl,-no-as-needed
    PROPS BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "/errorError:$ORIGIN/../lib")

add_fixture(fixture_test_rpath_ok SOURCES tests/test_vars.cpp LINK_LIBS hook_mmap LINK_OPTS -Wl,-no-as-needed,--disable-new-dtags
    PROPS BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "$ORIGIN/../lib")

add_fixture(fixture_test_rpath_nok SOURCES tests/test_vars.cpp LINK_LIBS hook_mmap LINK_OPTS -Wl,-no-as-needed,--disable-new-dtags
    PROPS BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "/errorError")

add_fixture(fixture_test_rpath_kinda SOURCES tests/test_vars.cpp LINK_LIBS hook_mmap LINK_OPTS -Wl,-no-as-needed,--disable-new-dtags
    PROPS BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "/errorError:$ORIGIN/../lib")

add_fixture(fixture_test_weak_copy SOURCES tests/test_weak_copy.cpp LINK_LIBS weak COMP_OPTS -fno-pic LINK_OPTS -no-pie -Wl,--no-as-needed
    PROPS POSITION_INDEPENDENT_CODE OFF
    PATCH [[dynsym=0x$(readelf -SW "$1" | grep -o ' \.dynsym .*' | awk '{ print $4 }')]]
    [[dynstr=0x$(readelf -SW "$1" | grep -o ' \.dynstr .*' | awk '{ print $4 }')]]
    [[idx=$(readelf --dyn-syms -W "$1" | awk '$8 == "weak_thing" { print $1 + 0 }')]]
    [[test -n "$idx"]]
    [[entry=$(($dynsym + $idx * 24))]]
    [[name=$(od -An -tu4 -j $entry -N4 "$1")]]
    [[printf '\041' | dd of="$1" bs=1 seek=$(($entry + 4)) conv=notrunc status=none]]
    [[printf q | dd of="$1" bs=1 seek=$(($dynstr + $name + 9)) conv=notrunc status=none]]
)

add_fixture(fixture_test_shzero SOURCES tests/test.cpp
    PATCH [[size_at=$(($(readelf -h "$1" | awk '/Start of section headers/{print $5}') + 64 * $(readelf -SW "$1" | sed -n 's/^ *\[ *\([0-9]*\)\] \.rela.dyn .*/\1/p') + 32))]]
    [[printf '\000\000\000\000\000\000\000\000' | dd of="$1" bs=1 seek=$size_at conv=notrunc status=none]]
)

add_fixture(fixture_test_disagree SOURCES tests/test.cpp
    PATCH [[size_at=$(($(readelf -h "$1" | awk '/Start of section headers/{print $5}') + 64 * $(readelf -SW "$1" | sed -n 's/^ *\[ *\([0-9]*\)\] \.rela.dyn .*/\1/p') + 32))]]
    [[printf '\030\000\000\000\000\000\000\000' | dd of="$1" bs=1 seek=$size_at conv=notrunc status=none]]
)

add_fixture(fixture_test_onetag SOURCES tests/test.cpp
    PATCH [[tag_at=$((0x$(readelf -SW "$1" | grep -o ' \.dynamic .*' | awk '{print $4}') + 16 * $(readelf -dW "$1" | awk '/^ *0x/ && $2 == "(RELASZ)" {print n+0} /^ *0x/ {n++}')))]]
    [[printf '\025' | dd of="$1" bs=1 seek=$tag_at conv=notrunc status=none]]
)

add_fixture(fixture_test_rwx SOURCES tests/test.cpp LINK_OPTS -static
    PATCH [[printf '\007' | dd of="$1" bs=1 seek=$((64 + 56 * $(readelf -lW "$1" | awk '/^  [A-Z]/ && $1 == "LOAD" && /E 0x[0-9a-f]+$/ {print n+0} /^  [A-Z]/ && $1 != "Type" {n++}' | head -n 1) + 4)) conv=notrunc status=none]]
)

add_fixture(fixture_test_unaligned SOURCES tests/test.cpp LINK_OPTS -no-pie
    PATCH [[printf '\100' | dd of="$1" bs=1 seek=$((64 + 56 * $(readelf -lW "$1" | awk '/^  [A-Z]/ && $1 == "LOAD" {print n+0} /^  [A-Z]/ && $1 != "Type" {n++}' | head -n 1) + 8)) conv=notrunc status=none]]
    [[printf '\100' | dd of="$1" bs=1 seek=$((64 + 56 * $(readelf -lW "$1" | awk '/^  [A-Z]/ && $1 == "LOAD" {print n+0} /^  [A-Z]/ && $1 != "Type" {n++}' | head -n 1) + 16)) conv=notrunc status=none]]
)

add_fixture(fixture_test_align0 SOURCES tests/test.cpp LINK_OPTS -no-pie
    PATCH [[readelf -lW "$1" | awk '/^  [A-Z]/ && $1 == "LOAD" {print 64 + 56 * n + 48} /^  [A-Z]/ && $1 != "Type" {n++}' | xargs -I{} dd if=/dev/zero of="$1" bs=1 count=8 seek={} conv=notrunc status=none]]
)

add_fixture(fixture_test_align3 SOURCES tests/test.cpp COMP_OPTS -fno-pie LINK_OPTS -no-pie
    PATCH [[readelf -lW "$1" | awk '/^  [A-Z]/ && $1 == "LOAD" {print 64 + 56 * n + 48} /^  [A-Z]/ && $1 != "Type" {n++}' | xargs -I{} sh -c 'printf "\000\060\000\000\000\000\000\000" | dd of="$0" bs=1 seek={} conv=notrunc status=none' "$1"]]
)

add_fixture(fixture_test_align_evil SOURCES tests/test.cpp COMP_OPTS -fno-pie LINK_OPTS -no-pie
    PATCH [[readelf -lW "$1" | awk '/^  [A-Z]/ && $1 == "LOAD" {print 64 + 56 * n + 48} /^  [A-Z]/ && $1 != "Type" {n++}' | xargs -I{} sh -c 'printf "\x00\x00\x00\x00\x00\x00\x00\x40" | dd of="$0" bs=1 seek={} conv=notrunc status=none' "$1"]]
)

add_fixture(fixture_test_relrent_wrong SOURCES tests/test_ptr.cpp LINK_OPTS -Wl,-z,pack-relative-relocs
    PATCH [[printf '\016' | dd of="$1" bs=1 seek=$((0x$(readelf -SW "$1" | grep -o ' \.dynamic .*' | awk '{print $4}') + 16 * $(readelf -dW "$1" | awk '/^ *0x/ && $2 == "(RELRENT)" {print n+0} /^ *0x/ {n++}') + 8)) conv=notrunc status=none]]
)

add_fixture(fixture_test_relr2debug SOURCES tests/test.cpp LINK_OPTS -Wl,-z,pack-relative-relocs
    PATCH [[printf '\025' | dd of="$1" bs=1 seek=$((0x$(readelf -SW "$1" | grep -o ' \.dynamic .*' | awk '{print $4}') + 16 * $(readelf -dW "$1" | awk '/^ *0x/ && $2 == "(RELR)" {print n+0} /^ *0x/ {n++}'))) conv=notrunc status=none]]
)

add_fixture(fixture_test_relrsz2debug SOURCES tests/test_ptr.cpp LINK_OPTS -Wl,-z,pack-relative-relocs
    PATCH [[printf '\025' | dd of="$1" bs=1 seek=$((0x$(readelf -SW "$1" | grep -o ' \.dynamic .*' | awk '{print $4}') + 16 * $(readelf -dW "$1" | awk '/^ *0x/ && $2 == "(RELRSZ)" {print n+0} /^ *0x/ {n++}'))) conv=notrunc status=none]]
)

add_fixture(fixture_test_relr_huge SOURCES tests/test_ptr.cpp LINK_OPTS -Wl,-z,pack-relative-relocs
    PATCH [[printf '\000\000\000\000\000\000\020' | dd of="$1" bs=1 seek=$((0x$(readelf -SW "$1" | grep -o ' \.dynamic .*' | awk '{print $4}') + 16 * $(readelf -dW "$1" | awk '/^ *0x/ && $2 == "(RELR)" {print n+0} /^ *0x/ {n++}') + 8)) conv=notrunc status=none]]
)

add_fixture(fixture_test_relrsz_huge SOURCES tests/test_ptr.cpp LINK_OPTS -Wl,-z,pack-relative-relocs
    PATCH [[printf '\000\000\000\000\000\000\020' | dd of="$1" bs=1 seek=$((0x$(readelf -SW "$1" | grep -o ' \.dynamic .*' | awk '{print $4}') + 16 * $(readelf -dW "$1" | awk '/^ *0x/ && $2 == "(RELRSZ)" {print n+0} /^ *0x/ {n++}') + 8)) conv=notrunc status=none]]
)

add_fixture(fixture_test_relrsz_wrong SOURCES tests/test_ptr.cpp LINK_OPTS -Wl,-z,pack-relative-relocs
    PATCH [[printf '\121\000\000\000\000\000\000\000' | dd of="$1" bs=1 seek=$((0x$(readelf -SW "$1" | grep -o ' \.dynamic .*' | awk '{print $4}') + 16 * $(readelf -dW "$1" | awk '/^ *0x/ && $2 == "(RELRSZ)" {print n+0} /^ *0x/ {n++}') + 8)) conv=notrunc status=none]]
)

add_fixture(fixture_test_relr_bitmap SOURCES tests/test_ptr.cpp LINK_OPTS -Wl,-z,pack-relative-relocs
    PATCH [[printf '\367' | dd of="$1" bs=1 seek=$((0x$(readelf -SW "$1" | grep -o ' \.relr\.dyn .*' | awk '{print $4}'))) conv=notrunc status=none]]
)

add_fixture(fixture_test_nophdr_static SOURCES tests/test_auxv.cpp LINK_OPTS -static
    PATCH [[readelf -lW "$1" | awk '/^  [A-Z]/ && $1 == "PHDR" {print 64 + 56 * n} /^  [A-Z]/ && $1 != "Type" {n++}' | head -n 1 | xargs -I{} dd if=/dev/zero of="$1" bs=1 count=4 seek={} conv=notrunc status=none]]
)

add_fixture(fixture_test_2phdr SOURCES tests/test_auxv.cpp LINK_OPTS -static
    PATCH [[readelf -lW "$1" | awk '/^  [A-Z]/ && $1 == "NOTE" {print 64 + 56 * n} /^  [A-Z]/ && $1 != "Type" {n++}' | head -n 2 | xargs -I{} sh -c 'printf "\006\000\000\000" | dd of="$0" bs=1 seek={} conv=notrunc status=none' "$1"]]
)

add_fixture(fixture_test_nophdr SOURCES tests/test.cpp
    PATCH [[printf '\000\000' | dd of="$1" bs=1 seek=54 conv=notrunc status=none]]
)

add_fixture(fixture_test_shstrndx_res SOURCES tests/test.cpp
    PATCH [[printf '\005\377' | dd of="$1" bs=1 seek=62 conv=notrunc status=none]]
)

add_fixture(fixture_test_shentsize0 SOURCES tests/test.cpp
    PATCH [[printf '\000\000' | dd of="$1" bs=1 seek=58 conv=notrunc status=none]]
)

add_fixture(fixture_test_shentsize8 SOURCES tests/test.cpp
    PATCH [[printf '\010\000' | dd of="$1" bs=1 seek=58 conv=notrunc status=none]]
)

add_fixture(fixture_test_shnum0 SOURCES tests/test.cpp
    PATCH [[printf '\000\000' | dd of="$1" bs=1 seek=60 conv=notrunc status=none]]
)

add_fixture(fixture_test_pnxnum_nosh SOURCES tests/test.cpp
    PATCH [[printf '\377\377' | dd of="$1" bs=1 seek=56 conv=notrunc status=none]]
    PATCH [[printf '\000\000' | dd of="$1" bs=1 seek=60 conv=notrunc status=none]]
    PATCH [[printf '\000\000\000\000\000\000\000\000' | dd of="$1" bs=1 seek=40 conv=notrunc status=none]]
)

add_fixture(fixture_test_pnxnum_shinfo SOURCES tests/test.cpp
    PATCH [[printf '\377\377' | dd of="$1" bs=1 seek=56 conv=notrunc status=none]]
)

add_fixture(fixture_test_relr_far SOURCES tests/test_ptr.cpp LINK_OPTS -Wl,-z,pack-relative-relocs
    PATCH [[printf '\000\000\000\000\000\001\000\000' | dd of="$1" bs=1 seek=$((0x$(readelf -SW "$1" | grep -o ' \.relr\.dyn .*' | awk '{print $4}'))) conv=notrunc status=none]]
)

add_fixture(fixture_test_none_reloc SOURCES tests/test.cpp COMP_OPTS -fno-pie LINK_OPTS -no-pie
    PATCH [[dd if=/dev/zero of="$1" bs=1 count=24 seek=$((0x$(readelf -SW "$1" | grep -o ' \.rela\.dyn .*' | awk '{print $4}') + 24 * $(readelf -rW "$1" | awk '/^Relocation section/ {if (seen++) exit} /^[0-9a-f]+ / {if (/_ZTISt13runtime_error/) {print n} n++}'))) conv=notrunc status=none]]
)

add_fixture(fixture_test_syment_wrong SOURCES tests/test.cpp
    PATCH [[printf '\010' | dd of="$1" bs=1 seek=$((0x$(readelf -SW "$1" | grep -o ' \.dynamic .*' | awk '{print $4}') + 16 * $(readelf -dW "$1" | awk '/^ *0x/ && $2 == "(SYMENT)" {print n+0} /^ *0x/ {n++}') + 8)) conv=notrunc status=none]]
)

add_fixture(fixture_test_dynstr_shsize0 SOURCES tests/test.cpp
    PATCH [[size_at=$(($(readelf -h "$1" | awk '/Start of section headers/{print $5}') + 64 * $(readelf -SW "$1" | sed -n 's/^ *\[ *\([0-9]*\)\] \.dynstr .*/\1/p') + 32))]]
    [[printf '\000\000\000\000\000\000\000\000' | dd of="$1" bs=1 seek=$size_at conv=notrunc status=none]]
)

add_fixture(fixture_test_shstrndx_ext SOURCES tests/test.cpp
    PATCH [[printf "\\$(printf %03o $(readelf -hW "$1" | awk '/Section header string table index/ {print $NF}'))\000\000\000" | dd of="$1" bs=1 seek=$(( $(readelf -hW "$1" | awk '/Start of section headers/ {print $5}') + 40 )) conv=notrunc status=none]]
    PATCH [[printf '\377\377' | dd of="$1" bs=1 seek=62 conv=notrunc status=none]]
)

##### SOURCELESS #####
add_test(NAME fixture_test_mini COMMAND sh -c
    [[printf '\177ELF\002\001\001\000\000\000\000\000\000\000\000' > "$2" && "$1" -h -i "$2"]]
    sh $<TARGET_FILE:elfboi> ${CMAKE_BINARY_DIR}/tests/fixture_test_mini
)
set_tests_properties(fixture_test_mini PROPERTIES
    PASS_REGULAR_EXPRESSION "file is WAY too small"
)


### fixtures to be stripped
set(STRIPHEADERS
    fixture_test_rpath_ok
    fixture_test_rpath_nok
    fixture_test_rpath_kinda
    fixture_test_runpath_ok
    fixture_test_runpath_nok
    fixture_test_runpath_kinda
    fixture_test
    fixture_test_c
    fixture_test_big_bloom
    fixture_test_big_buckets
    fixture_test_dt_hash
    fixture_test_1bucket
)

strip_headers(${STRIPHEADERS})
list(TRANSFORM STRIPHEADERS APPEND "__headless" OUTPUT_VARIABLE FIXTURES_NOSHDR)

patch_fixture(fixture_test_big_buckets
    [[printf '\377\377\377\377' | dd of="$1__headless" bs=1 seek=$(( $(readelf -dW "$1__headless" | awk '/GNU_HASH/ {print $NF}') )) conv=notrunc status=none]]
)

patch_fixture(fixture_test_big_bloom
    [[printf '\377\377\377\377' | dd of="$1__headless" bs=1 seek=$(( $(readelf -dW "$1__headless" | awk '/GNU_HASH/ {print $NF}') + 8 )) conv=notrunc status=none]]
)

##### HOOKS #####
add_hook(hook_censor SOURCES src/hooks/hook_write.cpp PROPS OUTPUT_NAME "hook_censor")
add_hook(hook_exit SOURCES src/hooks/hook_exit.cpp PROPS OUTPUT_NAME "hook_exit")
add_hook(hook_freeze SOURCES src/hooks/hook_clock_gettime.cpp PROPS OUTPUT_NAME "hook_freeze")
add_hook(hook_mmap SOURCES src/hooks/hook_mmap.cpp PROPS OUTPUT_NAME "hook_mmap")
add_hook(hook_memcpy SOURCES src/hooks/hook_memcpy_print.cpp PROPS OUTPUT_NAME "hook_memcpy")
add_hook(hook_root SOURCES src/hooks/hook_geteuid.cpp PROPS OUTPUT_NAME "hook_root")
add_hook(weak SOURCES tests/test_weak.cpp)

add_custom_target(hooks DEPENDS
    hook_censor
    hook_exit
    hook_freeze
    hook_memcpy
    hook_mmap
    hook_root
    weak
)

if (OpenSSL_FOUND)
    add_hook(hook_crypto SOURCES src/hooks/hook_EVP_EncryptUpdate.cpp LINK_LIBS -lcrypto PROPS OUTPUT_NAME "hook_crypto")
    add_dependencies(hooks hook_crypto)
endif()


enable_testing()

##### INSPECT TESTS #####
set(INSPECT_FIXTURES
    fixture_test
    fixture_test_no_pie
    fixture_test_static
    fixture_test_stripped
    fixture_test_c
    fixture_test_vars
    fixture_test_constructor
)
list(APPEND INSPECT_FIXTURES ${FIXTURES_NOSHDR})
list(REMOVE_ITEM INSPECT_FIXTURES
    "fixture_test_big_buckets__headless"
    "fixture_test_big_bloom__headless"
)

##### EXEC TESTS #####
set(EXEC_FIXTURES
    fixture_test
    fixture_test_stripped
    fixture_test_c
    fixture_test_no_pie
    fixture_test_static
    fixture_test_vars
    fixture_test_constructor
    fixture_test_runpath_ok
    fixture_test_runpath_nok
    fixture_test_runpath_kinda
    fixture_test_rpath_ok
    fixture_test_rpath_nok
    fixture_test_rpath_kinda
    fixture_test_dt_relr
    fixture_test_thread_local
    fixture_test__large_align
    fixture_test_weak_copy
    fixture_test_glob_ptr
    fixture_test_init
    fixture_test_static_pie
    fixture_test_rwx
    fixture_test_unaligned
    fixture_test_align0
    fixture_test_align3
    fixture_test_align_evil
    fixture_test_shzero
    fixture_test_disagree
    fixture_test_onetag
    fixture_test_plt_only
    fixture_test_relrent_wrong
    fixture_test_relr2debug
    fixture_test_relr_huge
    fixture_test_relrsz2debug
    fixture_test_relrsz_huge
    fixture_test_relrsz_wrong
    fixture_test_relr_bitmap
    fixture_test_auxv
    fixture_test_nophdr_static
    fixture_test_2phdr
    fixture_test_static_pie_relr
    fixture_test_big_buckets__headless
    fixture_test_big_bloom__headless
    fixture_test_thread_start
    fixture_test_thread_stack
    fixture_test_shstrndx_res
    fixture_test_shentsize0
    fixture_test_shentsize8
    fixture_test_shnum0
    fixture_test_pnxnum_nosh
    fixture_test_pnxnum_shinfo
    fixture_test_dt_hash_fit
    fixture_test_dt_hash_long
    fixture_test_comm
    fixture_test_relr_far
    fixture_test_none_reloc
    fixture_test_constructor_state
    fixture_test_syment_wrong
    fixture_test_dynstr_shsize0
    fixture_test_throw
    fixture_test_throw_static
    fixture_test_throw_static_pie
)

set(KNOWN2FAIL_EXEC
    fixture_test_rpath_nok
    fixture_test_runpath_nok
)

if (LLD)
    list(APPEND EXEC_FIXTURES fixture_test_ifunc)
endif()

##### HOOK TESTS #####
set(HOOK_FIXTURES fixture_test_mmap)


set(TEST_FLAGS -h --elf_header -p --program_header -s --section_header -S --symbols -d --dynamic -r --reloc_entries)
foreach(fixture ${INSPECT_FIXTURES})
    set(fixture_flags ${TEST_FLAGS})
    if (fixture STREQUAL "fixture_test_static")
        list(REMOVE_ITEM fixture_flags "-r")
        list(REMOVE_ITEM fixture_flags "--reloc_entries")
    endif()

    foreach (flag ${fixture_flags})
        add_test(NAME ${fixture}__${flag} COMMAND $<TARGET_FILE:elfboi> ${flag} -i $<TARGET_FILE:${fixture}>)
    endforeach()

    add_test(NAME ${fixture}__all_flags COMMAND $<TARGET_FILE:elfboi> ${fixture_flags} -i $<TARGET_FILE:${fixture}>)
endforeach()

##### MISCELLANEOUS TESTS #####
add_test(NAME fixture_test_static_pie__-r COMMAND $<TARGET_FILE:elfboi> -r -i ${CMAKE_BINARY_DIR}/tests/fixture_test_static_pie)
set_tests_properties(fixture_test_static_pie__-r PROPERTIES
    PASS_REGULAR_EXPRESSION "R_X86_64_NONE"
)

add_test(NAME fixture_test_static_pie__--reloc_entries COMMAND $<TARGET_FILE:elfboi> --reloc_entries -i ${CMAKE_BINARY_DIR}/tests/fixture_test_static_pie)
set_tests_properties(fixture_test_static_pie__--reloc_entries PROPERTIES
    PASS_REGULAR_EXPRESSION "R_X86_64_NONE"
)

add_test(NAME fixture_test_nophdr__-h COMMAND $<TARGET_FILE:elfboi> -h -i ${CMAKE_BINARY_DIR}/tests/fixture_test_nophdr)
set_tests_properties(fixture_test_nophdr__-h PROPERTIES
    PASS_REGULAR_EXPRESSION "malformed file: ph_entsize = 0"
)

add_test(NAME fixture_test_nophdr__--elf_header COMMAND $<TARGET_FILE:elfboi> --elf_header -i ${CMAKE_BINARY_DIR}/tests/fixture_test_nophdr)
set_tests_properties(fixture_test_nophdr__--elf_header PROPERTIES
    PASS_REGULAR_EXPRESSION "malformed file: ph_entsize = 0"
)

add_test(NAME fixture_test_dt_hash__count COMMAND sh -c
    [=[a=$("$1" -S -i "$2" | grep 'Dynamic symbols') && b=$("$1" -S -i "$3" | grep 'Dynamic symbols') && [ "$a" = "$b" ]]=]
    sh $<TARGET_FILE:elfboi>
    $<TARGET_FILE:fixture_test_dt_hash>
    ${CMAKE_BINARY_DIR}/tests/fixture_test_dt_hash__headless
)

add_test(NAME fixture_test_1bucket__headless_chain
    COMMAND $<TARGET_FILE:elfboi> -S -i ${CMAKE_BINARY_DIR}/tests/fixture_test_1bucket__headless
)
set_tests_properties(fixture_test_1bucket__headless_chain PROPERTIES
    PASS_REGULAR_EXPRESSION "test_func5"
)

add_test(NAME fixture_test_runpath_ok__bare
    COMMAND $<TARGET_FILE:elfboi> -E fixture_test_runpath_ok
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/tests
)

add_test(NAME fixture_test_loud
    COMMAND $<TARGET_FILE:elfboi> -E ${CMAKE_BINARY_DIR}/tests/fixture_test
)
set_tests_properties(fixture_test_loud PROPERTIES
    PASS_REGULAR_EXPRESSION "--> Jumping..."
)

add_test(NAME fixture_test_quiet
    COMMAND $<TARGET_FILE:elfboi> --quiet -E ${CMAKE_BINARY_DIR}/tests/fixture_test
)
set_tests_properties(fixture_test_quiet PROPERTIES
    FAIL_REGULAR_EXPRESSION "--> Jumping..."
    PASS_REGULAR_EXPRESSION "I am a test executable."
)

add_test(NAME fixture_test_stderr
    COMMAND sh -c "$<TARGET_FILE:elfboi> -E ${CMAKE_BINARY_DIR}/tests/fixture_test 2>/dev/null"
)
set_tests_properties(fixture_test_stderr PROPERTIES
    FAIL_REGULAR_EXPRESSION "--> Jumping..."
    PASS_REGULAR_EXPRESSION "I am a test executable."
)

add_test(NAME fixture_test_wrong_arg
    COMMAND $<TARGET_FILE:elfboi> --typomaster -h -i ${CMAKE_BINARY_DIR}/tests/fixture_test
)
set_tests_properties(fixture_test_wrong_arg PROPERTIES
    PASS_REGULAR_EXPRESSION "Check arguments: --typomaster"
)

add_test(NAME fixture_test_leak_memory
    COMMAND sh -c "$<TARGET_FILE:elfboi> --hook getpid:nonexistenthook.so -E ${CMAKE_BINARY_DIR}/tests/fixture_test_leak_memory; test $? -eq 1"
)

add_test(NAME fixture_test_unknown_rtype_inspect
    COMMAND $<TARGET_FILE:elfboi> -r -i ${CMAKE_BINARY_DIR}/tests/fixture_test_unknown_rtype
)
set_tests_properties(fixture_test_unknown_rtype_inspect PROPERTIES
    PASS_REGULAR_EXPRESSION "<UNKNOWN>.*0xffffffffffffffff"
)

add_test(NAME fixture_test_unknown_rtype_exec
    COMMAND $<TARGET_FILE:elfboi> -q -E ${CMAKE_BINARY_DIR}/tests/fixture_test_unknown_rtype
)
set_tests_properties(fixture_test_unknown_rtype_exec PROPERTIES
    PASS_REGULAR_EXPRESSION "error: r_type = 16 not implemented"
)

add_test(NAME fixture_test_plt_bug_6_1
    COMMAND $<TARGET_FILE:elfboi> -r -i ${CMAKE_BINARY_DIR}/tests/fixture_test_leak_memory
)
set_tests_properties(fixture_test_plt_bug_6_1 PROPERTIES
    PASS_REGULAR_EXPRESSION "R_X86_64_JUMP_SLOT.*getpid"
)

add_test(NAME fixture_test_runpath_ld_path COMMAND sh -c
    [[d=$(mktemp -d "${TMPDIR:-/tmp}/runpath_alt.XXXXXX") && cp "$3" "$d/hook_mmap.so" && LD_DEBUG=files LD_LIBRARY_PATH="$d" "$1" -E "$2" 2>&1; rm -rf "$d"]]
    sh $<TARGET_FILE:elfboi> $<TARGET_FILE:fixture_test_runpath_ok> $<TARGET_FILE:hook_exit>)
set_tests_properties(fixture_test_runpath_ld_path PROPERTIES
    PASS_REGULAR_EXPRESSION "file=[^ ]*runpath_alt[^ ]*/hook_mmap.so"
)


set(EXEC_FLAGS -E --exec)
foreach(fixture ${EXEC_FIXTURES})
    foreach(flag ${EXEC_FLAGS})
        add_test(NAME ${fixture}_exec_${flag} COMMAND $<TARGET_FILE:elfboi> -q ${flag} $<TARGET_FILE:${fixture}>)
        if (fixture STREQUAL "fixture_test_constructor")
            set_tests_properties(${fixture}_exec_${flag} PROPERTIES
                PASS_REGULAR_EXPRESSION "hello\\(\\)\ng_test\\(\\)\nmain\\(\\)\ng_test = 777"
            )
        endif()
        if (fixture STREQUAL "fixture_test_dt_relr")
            set_tests_properties(${fixture}_exec_${flag} PROPERTIES
                PASS_REGULAR_EXPRESSION "one\ntwo\nthree\nfour\nfive\nsix\nseven\neight\nnine\n0\n1\n2\n3\n4\n5\n6\n7\n8\n9"
            )
        endif()
        if (fixture STREQUAL "fixture_test_static_pie_relr")
            set_tests_properties(${fixture}_exec_${flag} PROPERTIES
                PASS_REGULAR_EXPRESSION "one\ntwo\nthree\nfour\nfive\nsix\nseven\neight\nnine\n0\n1\n2\n3\n4\n5\n6\n7\n8\n9"
            )
        endif()
        if (fixture STREQUAL "fixture_test_thread_local")
            set_tests_properties(${fixture}_exec_${flag} PROPERTIES
                WILL_FAIL TRUE
                PASS_REGULAR_EXPRESSION "GLOBAL COUNTER = -69"
                FAIL_REGULAR_EXPRESSION "finished counting 5000!"
            )
        endif()
        if (fixture STREQUAL "fixture_test_weak_copy")
            set_tests_properties(${fixture}_exec_${flag} PROPERTIES
                PASS_REGULAR_EXPRESSION "value = 0"
                FAIL_REGULAR_EXPRESSION "value = 777"
            )
        endif()
        if (fixture STREQUAL "fixture_test_init")
            set_tests_properties(${fixture}_exec_${flag} PROPERTIES
                PASS_REGULAR_EXPRESSION "pre_init\\(\\)\ndt_init\\(\\)\ninit\\(\\)\nmain\\(\\)\nfini\\(\\)\ndt_fini\\(\\)"
            )
        endif()
        if (fixture STREQUAL "fixture_test_plt_only")
            set_tests_properties(${fixture}_exec_${flag} PROPERTIES
                PASS_REGULAR_EXPRESSION "test"
            )
        endif()
        if (fixture STREQUAL "fixture_test_relrent_wrong")
            set_tests_properties(${fixture}_exec_${flag} PROPERTIES
                PASS_REGULAR_EXPRESSION "malformed file: DT_RELRENT = 14"
            )
        endif()
        if (fixture STREQUAL "fixture_test_relr2debug")
            set_tests_properties(${fixture}_exec_${flag} PROPERTIES
                PASS_REGULAR_EXPRESSION "malformed file: DT_RELR missing"
            )
        endif()
        if (fixture STREQUAL "fixture_test_relrsz2debug")
            set_tests_properties(${fixture}_exec_${flag} PROPERTIES
                PASS_REGULAR_EXPRESSION "malformed file: DT_RELRSZ missing"
            )
        endif()
        if (fixture STREQUAL "fixture_test_relr_huge")
            set_tests_properties(${fixture}_exec_${flag} PROPERTIES
                PASS_REGULAR_EXPRESSION "malformed file: no PT_LOAD segment for virtual address"
            )
        endif()
        if (fixture STREQUAL "fixture_test_relrsz_wrong")
            set_tests_properties(${fixture}_exec_${flag} PROPERTIES
                PASS_REGULAR_EXPRESSION "malformed file: DT_RELRSZ = 81"
            )
        endif()
        if (fixture STREQUAL "fixture_test_relrsz_huge")
            set_tests_properties(${fixture}_exec_${flag} PROPERTIES
                PASS_REGULAR_EXPRESSION "malformed file: offset"
            )
        endif()
        if (fixture STREQUAL "fixture_test_relr_bitmap")
            set_tests_properties(${fixture}_exec_${flag} PROPERTIES
                PASS_REGULAR_EXPRESSION "malformed file: DT_RELR is really messed up"
            )
        endif()
        if (fixture STREQUAL "fixture_test_align_evil")
            set_tests_properties(${fixture}_exec_${flag} PROPERTIES
                PASS_REGULAR_EXPRESSION "malformed file: offset ="
            )
        endif()
        if (fixture STREQUAL "fixture_test_2phdr")
            set_tests_properties(${fixture}_exec_${flag} PROPERTIES
                PASS_REGULAR_EXPRESSION "malformed file: second PT_PHDR found"
            )
        endif()
        if (fixture STREQUAL "fixture_test_big_buckets__headless")
            set_tests_properties("fixture_test_big_buckets__headless_exec_${flag}" PROPERTIES
                PASS_REGULAR_EXPRESSION "malformed file: DT_GNU_HASH too small"
            )
        endif()
        if (fixture STREQUAL "fixture_test_big_bloom__headless")
            set_tests_properties("fixture_test_big_bloom__headless_exec_${flag}" PROPERTIES
                PASS_REGULAR_EXPRESSION "malformed file: DT_GNU_HASH too small"
            )
        endif()
        if (fixture STREQUAL "fixture_test_dt_hash_long")
            set_tests_properties("fixture_test_dt_hash_long_exec_${flag}" PROPERTIES
                PASS_REGULAR_EXPRESSION "malformed file: DT_HASH too small"
            )
        endif()
        if (fixture STREQUAL "fixture_test_thread_start")
            set_tests_properties("fixture_test_thread_start_exec_${flag}" PROPERTIES
                PASS_REGULAR_EXPRESSION "g_counter = 10000"
            )
        endif()
        if (fixture STREQUAL "fixture_test_shstrndx_res")
            set_tests_properties("fixture_test_shstrndx_res_exec_${flag}" PROPERTIES
                PASS_REGULAR_EXPRESSION "malformed file: e_shstrndx = 65285"
            )
        endif()
        if (fixture STREQUAL "fixture_test_shentsize0")
            set_tests_properties("fixture_test_shentsize0_exec_${flag}" PROPERTIES
                PASS_REGULAR_EXPRESSION "malformed file: sh_entsize = 0"
            )
        endif()
        if (fixture STREQUAL "fixture_test_shentsize8")
            set_tests_properties("fixture_test_shentsize8_exec_${flag}" PROPERTIES
                PASS_REGULAR_EXPRESSION "malformed file: sh_entsize = 8"
            )
        endif()
        if (fixture STREQUAL "fixture_test_shnum0")
            set_tests_properties("fixture_test_shnum0_exec_${flag}" PROPERTIES
                PASS_REGULAR_EXPRESSION "malformed file: sh_num = 0, sh_size = 0"
            )
        endif()
        if (fixture STREQUAL "fixture_test_pnxnum_nosh")
            set_tests_properties("fixture_test_pnxnum_nosh_exec_${flag}" PROPERTIES
                PASS_REGULAR_EXPRESSION "malformed file: ph_num = 65535, sh_num = 0"
            )
        endif()
        if (fixture STREQUAL "fixture_test_pnxnum_shinfo")
            set_tests_properties("fixture_test_pnxnum_shinfo_exec_${flag}" PROPERTIES
                PASS_REGULAR_EXPRESSION "malformed file: ph_num = 65535, sh_info = 0"
            )
        endif()
        if (fixture STREQUAL "fixture_test_comm")
            set_tests_properties("fixture_test_comm_exec_${flag}" PROPERTIES
                PASS_REGULAR_EXPRESSION "comm = fixture_test_co"
            )
        endif()
        if (fixture STREQUAL "fixture_test_relr_far")
            set_tests_properties("fixture_test_relr_far_exec_${flag}" PROPERTIES
                PASS_REGULAR_EXPRESSION "malformed file: offset = 0x10000000000 "
            )
        endif()
        if (fixture STREQUAL "fixture_test_ifunc")
            set_tests_properties("fixture_test_ifunc_exec_${flag}" PROPERTIES
                PASS_REGULAR_EXPRESSION "main\nfunc_impl"
            )
        endif()
        if (fixture STREQUAL "fixture_test_none_reloc")
            set_tests_properties("fixture_test_none_reloc_exec_${flag}" PROPERTIES
                PASS_REGULAR_EXPRESSION "I am a test executable."
            )
        endif()
        if (fixture STREQUAL "fixture_test_syment_wrong")
            set_tests_properties("fixture_test_syment_wrong_exec_${flag}" PROPERTIES
                PASS_REGULAR_EXPRESSION "malformed file: dynsym entry size = 8"
            )
        endif()
        if (fixture IN_LIST KNOWN2FAIL_EXEC)
            set_tests_properties(${fixture}_exec_${flag} PROPERTIES WILL_FAIL TRUE)
        endif()
    endforeach()
endforeach()

foreach(flag ${EXEC_FLAGS})
    add_test(NAME fixture_test_args_exec_${flag} COMMAND $<TARGET_FILE:elfboi> ${flag} ${CMAKE_BINARY_DIR}/tests/fixture_test_args -x -y -z foo bar baz)
    set_tests_properties(fixture_test_args_exec_${flag} PROPERTIES
        PASS_REGULAR_EXPRESSION "bar\nbaz\noptind = 5"
        FAIL_REGULAR_EXPRESSION "-x\n-y\n-z\nfoo"
    )
endforeach()

set(HOOK_FLAGS --hook mmap:$<TARGET_FILE:hook_mmap> -E)
foreach(fixture ${HOOK_FIXTURES})
    add_test(NAME ${fixture}__hook COMMAND $<TARGET_FILE:elfboi> ${HOOK_FLAGS} $<TARGET_FILE:fixture_test_mmap>)
    set_tests_properties(${fixture}__hook PROPERTIES
        PASS_REGULAR_EXPRESSION "hello from hook_function"
    )
endforeach()

add_test(NAME fixture_test_exit__hook_override COMMAND $<TARGET_FILE:elfboi> --hook exit:${CMAKE_BINARY_DIR}/lib/hook_exit.so -E $<TARGET_FILE:fixture_test_exit>)
set_tests_properties(fixture_test_exit__hook_override PROPERTIES
    PASS_REGULAR_EXPRESSION "Exiting via external hook \\(0\\)\\."
)

add_test(NAME fixture_test_shstrndx_ext COMMAND $<TARGET_FILE:elfboi> -h -i $<TARGET_FILE:fixture_test_shstrndx_ext>)
set_tests_properties(fixture_test_shstrndx_ext PROPERTIES
    PASS_REGULAR_EXPRESSION "malformed file: sh_num = [0-9]+, sh_link = [1-9][0-9]*"
)

set(PATCH_FIXTURES fixture_test_compare)
if (CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    set(PATCH_FLAGS --ignore_errors --patch "7d 09:7c 09" -E)
elseif (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    set(PATCH_FLAGS --ignore_errors --patch "7d 07:7c 07" -E)
endif()
set(PATCH_FLAGS_OVERFLOW --patch "7d 09:7d 09ff" -E)
set(PATCH_FLAGS_GREASY_FINGERS --patch "zz yy:xx qq" -E)

foreach(fixture ${PATCH_FIXTURES})
    add_test(NAME ${fixture}__patch COMMAND $<TARGET_FILE:elfboi> ${PATCH_FLAGS} $<TARGET_FILE:fixture_test_compare>)

    add_test(NAME ${fixture}__patch_overflow COMMAND $<TARGET_FILE:elfboi> ${PATCH_FLAGS_OVERFLOW} $<TARGET_FILE:fixture_test_compare>)
    set_tests_properties(${fixture}__patch_overflow PROPERTIES
        PASS_REGULAR_EXPRESSION "error: result out of range!"
    )

    add_test(NAME ${fixture}__patch_typos COMMAND $<TARGET_FILE:elfboi> ${PATCH_FLAGS_GREASY_FINGERS} $<TARGET_FILE:fixture_test_compare>)
    set_tests_properties(${fixture}__patch_typos PROPERTIES
        PASS_REGULAR_EXPRESSION "error: not a valid number!"
    )
endforeach()

set(BLOCK_FIXTURES
    fixture_test
    fixture_test_static
)
set(BLOCK_FLAGS --block_symbols fwrite -q -E)

foreach(fixture ${BLOCK_FIXTURES})
    add_test(NAME ${fixture}__block COMMAND $<TARGET_FILE:elfboi> ${BLOCK_FLAGS} $<TARGET_FILE:${fixture}>)

    if (fixture STREQUAL "fixture_test")
        set_tests_properties(${fixture}__block PROPERTIES
            PASS_REGULAR_EXPRESSION "blocked symbol fwrite"
        )
    endif()
endforeach()


set(BADARG_FIXTURES fixture_test)
set(BADARG_FLAGS --patch --block_symbols --hook)

foreach(fixture ${BADARG_FIXTURES})
    foreach(args ${BADARG_FLAGS})
        add_test(NAME ${fixture}_${args}__bad_args COMMAND $<TARGET_FILE:elfboi> ${args})
        set_tests_properties(${fixture}_${args}__bad_args PROPERTIES
            PASS_REGULAR_EXPRESSION ".*string missing!"
        )
    endforeach()
endforeach()


set(KNOWN2FAIL_REF
    fixture_test__headless
    fixture_test_c__headless
    fixture_test_rpath_ok__headless
    fixture_test_rpath_nok__headless
    fixture_test_rpath_kinda__headless
    fixture_test_runpath_ok__headless
    fixture_test_runpath_nok__headless
    fixture_test_runpath_kinda__headless
    fixture_test_dt_hash__headless
    fixture_test_1bucket__headless
    #    fixture_test_big_bloom__headless
)

if (Python3_FOUND AND PYELFTOOLS_MISSING EQUAL 0)
    foreach(fixture ${INSPECT_FIXTURES})
            add_test(NAME ${fixture}_vs_reference
                COMMAND ${Python3_EXECUTABLE}
                        ${CMAKE_SOURCE_DIR}/tests/compare_readelf.py
                        $<TARGET_FILE:elfdump>
                        ${CMAKE_SOURCE_DIR}/tests/reference_dump.py
                        $<TARGET_FILE:${fixture}>
                    )
            if (fixture IN_LIST KNOWN2FAIL_REF)
                set_tests_properties(${fixture}_vs_reference PROPERTIES WILL_FAIL TRUE)
            endif()
    endforeach()
endif()

add_custom_target(fixtures)
get_property(all_fixtures DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
list(FILTER all_fixtures INCLUDE REGEX "^fixture_")
add_dependencies(fixtures ${all_fixtures})
