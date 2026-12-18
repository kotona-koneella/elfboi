# Test fixtures

The test groups, how to run them and the expected failures are described under
[Testing](../README.md#testing) in the main README.

| Fixture | Properties | Inspection | Exec | Reference | Other |
|---|---|---|---|---|---|
| `fixture_test` | default build (PIE, dynamic) | yes | yes | yes | blocked-import test (`--block_symbols`); status line on `stderr`, removed by `--quiet`; unknown option rejected |
| `fixture_test_no_pie` | `-no-pie` | yes | yes | yes | |
| `fixture_test_static` | `-static` (inspection without `-r`) | yes | yes | yes | `--block_symbols` test |
| `fixture_test_rwx` | `-static`, the writable segment patched to `RWE` after linking | | yes | | |
| `fixture_test_unaligned` | `-no-pie`, first `PT_LOAD` patched to start off a page boundary | | yes | | |
| `fixture_test_shzero` | the `.rela.dyn` header's size patched to 0 (a second variant patches it to one entry) | | yes | | |
| `fixture_test_onetag` | `DT_RELASZ` patched away, leaving `DT_RELA` alone | | yes | | |
| `fixture_test_plt_only` | `-nostartfiles`, `.rela.plt` without `.rela.dyn` | | yes, output checked | | |
| `fixture_test_relrent_wrong` | `DT_RELRENT` patched to a value other than 8, must be rejected | | yes (rejected as malformed) | | |
| `fixture_test_{relr2debug,relrsz2debug}` | `DT_RELR` or `DT_RELRSZ` patched away, leaving the other | | yes (rejected as malformed) | | |
| `fixture_test_{relrsz_wrong,relrsz_huge}` | `DT_RELRSZ` patched to a non-multiple of 8, or to run far past the table | | yes (rejected as malformed) | | |
| `fixture_test_relr_huge` | the `DT_RELR` address patched to lie outside every `PT_LOAD` | | yes (rejected as malformed) | | |
| `fixture_test_relr_bitmap` | first `DT_RELR` entry patched into a bitmap | | yes (rejected as malformed) | | |
| `fixture_test_auxv` | `-static`, checks `AT_EXECFN` and `AT_PHDR` | | yes | | |
| `fixture_test_stripped` | symbol table stripped (`-s`) | yes | yes | yes | |
| `fixture_test_c` | written in C | yes | yes | yes | |
| `fixture_test_vars` | global variables | yes | yes | yes | hook test (`hook_mmap`) |
| `fixture_test_constructor` | a constructor and a destructor | yes | yes, output checked | yes | |
| `fixture_test_compare` | patch target | | | | patch tests, including two bad-input cases |
| `fixture_test_args` | takes arguments, built with `-fdirect-access-external-data` | | yes, output checked | | |
| `fixture_test_thread_local` | `thread_local` counters in several threads | | expected failure | | |
| `fixture_test_dt_relr` | linked with `-z pack-relative-relocs` | | yes | | |
| `fixture_test_glob_ptr` | 250 global pointers with gaps, packed relative relocations, self-checking | | yes | | |
| `fixture_test_init` | pre-init, `DT_INIT`, init array, destructor and `DT_FINI` | | yes, output order checked | | |
| `fixture_test_weak_copy` | weak undefined `COPY` symbol, patched after linking | | yes, output checked | | |
| `fixture_test_static_pie` | `-static-pie` | | yes | | |
| `fixture_test_static_pie_relr` | `-static-pie` linked with `-z pack-relative-relocs` | | yes, output checked | | |
| `fixture_test_throw{,_static,_static_pie}` | default build, `-static` or `-static-pie`; a C++ exception thrown and caught | | yes | | |
| `fixture_test_runpath_{ok,nok,kinda}` | `DT_RUNPATH`: a valid directory, an invalid one, an invalid one then a valid one; links `hook_mmap` | | yes (`nok` is an expected failure) | | `ok` also run by a bare file name from the tests directory, and with `LD_LIBRARY_PATH` set to a directory holding another `hook_mmap.so`, which must be the one loaded |
| `fixture_test_rpath_{ok,nok,kinda}` | the same three cases with `DT_RPATH` | | yes (`nok` is an expected failure) | | |
| `fixture_test__large_align` | `-z max-page-size=0x200000` (`p_align` of 2 MiB) | | yes | | |
| `fixture_test_{shstrndx_res,shentsize0,shentsize8,shnum0}` | ELF header or section-header fields patched: a reserved `e_shstrndx`, `e_shentsize` of 0 or 8, `e_shnum` of 0 | | yes (rejected as malformed) | | |
| `fixture_test_pnxnum_{nosh,shinfo}` | `e_phnum` patched to `0xffff`: once with the section headers removed, once with section 0's `sh_info` left at 0 | | yes (rejected as malformed) | | |
| `fixture_test_shstrndx_ext` | `e_shstrndx` set to `0xffff`, the real index moved to section 0's `sh_link` | | | | `-h` run, rejected as malformed |
| `fixture_test_nophdr` | `e_phentsize` patched to 0 | | | | `-h` and `--elf_header` runs, rejected as malformed |
| `fixture_test_nophdr_static` | `-static`, the type of the `PT_PHDR` entry zeroed (no `PT_PHDR`) | | yes | | |
| `fixture_test_2phdr` | `-static`, the `PT_NOTE` entry patched into a second `PT_PHDR` | | yes (rejected as malformed) | | |
| `fixture_test_relr_far` | the first `DT_RELR` entry patched to lie far outside the image | | yes (rejected as malformed) | | |
| `fixture_test_syment_wrong` | `DT_SYMENT` patched to 8 (the dynamic symbol entry size is 24) | | yes (rejected as malformed) | | |
| `fixture_test_dynstr_shsize0` | the `.dynstr` section header's `sh_size` patched to 0; the dynamic section is intact and wins | | yes | | |
| `fixture_test_none_reloc` | `-no-pie`, the `.rela.dyn` entry for one unused typeinfo copy overwritten with zeros (`R_X86_64_NONE`) | | yes, output checked | | |
| `fixture_test_ifunc` | an ifunc, linked with lld `--image-base=0x10000` (lowest `p_vaddr` not 0) | | yes, output checked | | |
| `fixture_test_constructor_state` | a constructor keeps an `O_CLOEXEC` descriptor and installs a `SIGINT` handler; `main` checks both | | yes (by exit status) | | |
| `fixture_test_leak_memory` | `-no-pie` with a `COPY` entry for `cout`; calls `getpid` | | | | run with a hook library that does not exist: must end with exit status 1, not a crash |
| `fixture_test_comm` | prints its own `comm` | | yes, output checked (the name is cut to 15 characters) | | |
| `fixture_test_thread_{start,stack}` | threads incrementing a counter; the main thread's stack bounds as `pthread_getattr_np` reports them | | yes (`start` checks the count) | | |
| `fixture_test_{big_buckets,big_bloom}` | header-less copies with the GNU hash `nbuckets` or `bloom_size` patched to `0xffffffff` | | yes (rejected as malformed) | | |
| `fixture_test_dt_hash` | `--hash-style=sysv` | yes (header-less copy) | | | dynamic symbol count equals the unstripped copy's |
| `fixture_test_dt_hash_{fit,long}` | `--hash-style=sysv`, `nchain` patched to fill the segment exactly, or one word more | | yes (`long` rejected as malformed) | | |
| `fixture_test_1bucket` | shared library whose five exports share one hash bucket | yes (header-less copy) | | | the last symbol must be listed |
| `fixture_test_unknown_rtype` | shared library with a `thread_local` variable, so `.rela.dyn` holds a TLS relocation (`R_X86_64_DTPMOD64`) that `-r` cannot decode | | | | `-r -i` run: the entry is listed as `<UNKNOWN>` with the value `0xffffffffffffffff`; `-q -E` run: rejected with `r_type = 16 not implemented` |
| `fixture_test_mmap` | target of the `mmap` hook | | | | hook test (`hook_mmap`) |
| `fixture_test_exit` | calls `exit` | | | | user hook overriding `exit` (`hook_exit`) |
| `fixture_test_mini` | no source: 15 bytes of an ELF identification | | | | rejected as too small |
| `…__headless` | variants of `fixture_test`, `fixture_test_c` (an executable with no exports), the `RUNPATH`/`RPATH` fixtures, `fixture_test_dt_hash` and `fixture_test_1bucket` with the section headers removed (`objcopy --strip-sections`) | yes | | expected failure | |

Three more `-no-pie` copies have the `p_align` of every `PT_LOAD` patched: to 0 and to `0x3000`
(both run), and to a huge value, `fixture_test_align_evil` (rejected as malformed).
