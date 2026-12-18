# elfboi

```text
              ,-----O
 EXECUTABLE  /   ,~""
            /     \    LINKABLE
           /_-----_\
FORMAT   ,/ o     o \,
         ( )   ^   ( )   BINARY
         ", (IIIII) ,"
 OBJECT    \ \_m_/ /
            \_____/  INSPEKTOR
```

An x86-64 ELF parser and loader with holiday decorations, written from scratch in C++23.

`elfboi` parses x86-64 ELF binaries and displays information stored in the ELF
data structures. `elfboi` also implements a userland loader that maps the file's
segments, applies relocations in-process, builds a manufactured stack and `auxv`,
and jumps straight to the target's entry point. `elfboi` can manipulate the segments
and the relocation process allowing for completely in-memory binary modification
(patching, function hooking, etc).

Features:
- Elf64 data inspection
- Loads and runs ELF binaries itself: no `execve` and no `ld.so` handoff (dependencies are
  loaded with `dlopen`)
- Runs dynamic and static executables, PIE and non-PIE, including static-PIE
- Wide relocation support
- Startup behaviour close to the real thing
- `glibc`-like library search
- Works on files without section headers
- Function hooking interface with call-through
- Load-time patching
- Fixture driven test suite

Limitations:
- Linux x86-64 with glibc only
- No `thread_local` data in the target (Rust programs are likely to hit this)
- Not for untrusted binaries


Built and tested on Void Linux (glibc 2.41) with Clang 21.1.8 and GCC 14.2.1,
and on Ubuntu 26.04 (glibc 2.43) with GCC 15.2.0.

## Requirements

Building `elfboi` needs:
- A C++23 compiler with `std::print`: GCC 14 or newer, or Clang with a recent `libc++`
- `libc++` (the build always uses it with Clang) or `libstdc++` (GCC), CMake 3.20 or newer
  (the build is tested with 3.20.6)


The test fixtures also need:
- static `libc` (static and static-PIE fixtures)
- a linker that supports `-z pack-relative-relocs` (`DT_RELR` fixture)
- `objcopy` that accepts `--strip-sections` (fixtures without section headers)
- `readelf` from binutils, with `dd`, `od`, `awk`, `sed`, `grep` and `xargs` (the fixture patch
  steps and tests)

The fixtures are part of the default build, so on a machine without these tools build only the
`elfboi` target (see below).

GNU `objcopy` may not accept `--strip-sections` (the one in Ubuntu 26.04 does not). LLVM's does:
install `llvm-objcopy` (package `llvm` on Ubuntu) and point CMake at it:
```bash
cmake -B build -DCMAKE_OBJCOPY="$(command -v llvm-objcopy)" && cmake --build build
```

The following are optional. CMake looks for them at configure time and leaves out what depends
on a missing one:
- `python3` with `pyelftools`, tested with 0.33.2 (reference tests)
- OpenSSL development files (`hook_crypto`)
- `lld` (`fixture_test_ifunc`)

## Building

Everything `ctest` needs (`elfboi`, `elfdump`, stock hooks, test fixtures):
```bash
cmake -B build && cmake --build build
```

Just the `elfboi` executable, or just the hooks:
```bash
cmake --build build --target elfboi
cmake --build build --target hooks
```

Just the test fixtures:
```bash
cmake --build build --target fixtures
```

Run the test suite:
```bash
ctest --test-dir build
```

Debug build, with AddressSanitizer and UBSan enabled:
```bash
cmake -B build-debug -DCMAKE_BUILD_TYPE=Debug && cmake --build build-debug
```

## Usage

Inspection mode:
```bash
elfboi [flags] -i ./a.out
```

Loader mode:
```bash
elfboi [flags] [exec_opts] -E ./a.out [target_opts]
```

`elfboi --help` (`-?`) lists the options and `elfboi --version` (`-v`) prints the version.

### ELF inspection

`elfboi` has inspection modes that are similar to `readelf`. Output formatting differs
from `readelf` and `-r` also resolves symbols while `readelf` does not. The commands and
their respective `readelf` equivalent can be found below:

| Flag | Long form | Prints | `readelf` |
|---|---|---|---|
| `-h` | `--elf_header` | ELF64 header (`Elf64_Ehdr`) | `-h` |
| `-p` | `--program_header` | program headers (`Elf64_Phdr`) | `-l` |
| `-s` | `--section_header` | section headers (`Elf64_Shdr`) | `-S` |
| `-S` | `--symbols` | symbols (`Elf64_Sym`) | `-s` |
| `-d` | `--dynamic` | dynamic entries (`Elf64_Dyn`) | `-d` |
| `-r` | `--reloc_entries` | relocation entries (`Elf64_Rela`) | `-r` |
| `-L` | `--layout` | map of the file by segment: offsets, addresses and sizes | |

Inspection flags can be combined, for example:
```bash
elfboi -h -s -i a.out
```

`-L` gives you a quick, summarized view of the file. It displays the file's load segments, the
sections contained therein, as well as the parts that are not loaded.

To resolve symbols, `-r` loads the target's `DT_NEEDED` libraries with `dlopen`, including any
found through the file's own `DT_RUNPATH` or `DT_RPATH`, and loading a library runs its
constructors. Do not use `-r` on a file you do not trust. The other inspection flags only read
the file.

### ELF loader

`elfboi` loader mode supports the following options:

| Option | Function |
|---|---|
| `--hook target:hook` | install hook on target function |
| `--patch pattern:payload` | patch segments containing pattern with payload |
| `--block_symbols sym1,sym2,...` | abort loading if the binary imports any of the symbols. The check runs after the dependencies are loaded, so their constructors may already have run. It checks the binary's imports and is not a sandbox |
| `--ignore_errors` | tolerate unresolved symbols |
| `-q`, `--quiet` | do not print the loader's status messages; error messages are still printed |

The loader's status messages go to `stderr`, so `stdout` carries the target's output.

Colour is used only when the stream it goes to is a terminal: `stdout` for the help page, `stderr`
for the status prefix. Setting `NO_COLOR` to any value except an empty one turns it off.

Put the loader options before `-E`/`--exec` on the command line, as `elfboi` treats the
options following the target executable as the target's arguments.

Beyond the included test fixtures, `elfboi` is able to run programs such as `vim` (with plugins),
`htop` and `wget`. This has been confirmed with informal use, not with systematic testing, so
your mileage may vary. See below for details on what's supported and the known limitations.

## Function hooking

`elfboi` can replace a function that the target imports with one of your own, supplied as a
shared library:
```bash
elfboi --hook mmap:build/lib/hook_mmap.so -E ./a.out
```

`--hook target:hook` takes the name of the imported function and the path of the hook
library. The option can be repeated to hook several functions, and goes before `-E`. For
every hook `elfboi` prints a `Custom hook: ... *ACTIVE*` line with the GOT slot it rewrote
(unless `-q` is given).
Check first that the target calls the function through its PLT:
`elfboi -r -i ./a.out | grep mmap` should show an `R_X86_64_JUMP_SLOT` line.

How it works:
- A hook library exports one function, `extern "C" void* elfboi_init_hook(void* target_addr)`.
  `elfboi` loads the library with `dlopen`, looks up that one name and calls it once with the
  address of the real function. The hook returns the address of its own replacement function.
- While relocating the target, `elfboi` writes that address into the function's GOT slot
  instead of the real one, so the target's calls land in the hook.
- To call through, the hook keeps `target_addr` and calls it. A hook can also decide never
  to call the original.
- `src/hooks/hook_template.cpp` is a starting point: set the replacement's signature to
  match the function, add your code, build it as a shared library. The stock hooks in
  `src/hooks/` are built with `cmake --build build --target hooks`.

What to keep in mind:
- Only calls that the target makes through its own PLT are redirected
  (`R_X86_64_JUMP_SLOT`). Calls to the same function made from inside libc or another
  library are not.
- An import that is called without the PLT (code built with `-fno-plt`, for example) uses
  `R_X86_64_GLOB_DAT` and is not hooked. Static and static-PIE targets have no imports to hook.
- The signature is not checked. The hook has to match the real function's calling
  convention and return type exactly.
- A hook library keeps a single target address, so a hook that calls through serves one
  function.
- A hook on `exit` replaces the built-in exit hook.

### Included hooks

`src/hooks/` holds seven ready-made hooks and a template for writing your own. The
[hooks guide](src/hooks/README.md) describes each hook, with a command to try it and
the output to expect. A default build puts the libraries in `build/lib/`.

### Writing your own hook

Every hook has the same two parts: `elfboi_init_hook`, which stores `target_addr` and returns
the address of the replacement, and the replacement itself, whose signature must match the
function being hooked. Only the replacement changes. `hook_template.cpp` is the empty form of
it.

## Binary patching

`--patch pattern:payload` searches the target's loaded segments for a byte pattern and
overwrites it in memory. Both sides are hex bytes separated by spaces, and the option goes
before `-E`. Only one patch is applied: if the option is repeated, `elfboi` prints a warning on
`stderr` and uses the last one.
```bash
elfboi --patch "b8 01 00 00 00 c3 55 48:b8 00" -E /usr/bin/false; echo $?
```
Run on its own, `false` exits with status 1. Under this patch it exits 0.

The pattern is the `mov eax,1; ret` that returns the value 1 on the plain no-argument path of
`false`, plus the first two bytes of the code after it, which make the match unique. The
payload `b8 00` turns `mov eax,1` into `mov eax,0`, so `main` now returns 0. The patch also
works the other way round:
```bash
elfboi --patch "31 c0 c3 55 48:b0 01" -E /usr/bin/true; echo $?
```
This turns the `xor eax,eax` that returns 0 into `mov al,1`, so `true` exits with status 1.
The replacement has to stay two bytes long so that the `ret` after it is untouched, and
setting only `al` is enough because an exit status keeps only its low 8 bits.

The bytes depend on the build you have (these are from GNU coreutils 9.4), so look for your
own pattern first with `objdump -d -M intel $(command -v false)`.

How it works:
- The file on disk is never changed. The patch is applied to the in-memory copy of each
  segment, after the segment is copied from the file and before relocations. The pattern is
  therefore matched against the bytes as stored in the file.
- Each `PT_LOAD` segment is searched separately, over its file-backed bytes. With exactly one
  match in a segment, the payload is written and `elfboi` prints `*ACTIVE*`. With several
  matches in one segment nothing is patched there and every offset is printed as
  `*SKIPPED*`. With none, it prints `Pattern match not found *SKIPPED*`.
- The payload may be shorter than the pattern: only the payload's bytes are written,
  starting at the match, and the rest of the pattern is left alone. A payload longer than the
  pattern is rejected.
- Each byte is read from the hex digits it starts with, and anything after them in the same
  word is ignored: `12zz` is taken as `12`, and `0x9` as `00`. A word that does not start
  with a hex digit is rejected. A typo can therefore patch other bytes than you meant, so
  read your pattern and payload back before you run them.
- To count the matches before patching, use
  `env LC_ALL=C grep -obUaP '\xb8\x01\x00\x00\x00\xc3\x55\x48' "$(command -v false)" | wc -l`
  with your pattern's bytes. You want exactly one.

## What's supported

### Relocations

- Supported types: `R_X86_64_RELATIVE`, `R_X86_64_64`, `R_X86_64_GLOB_DAT`,
  `R_X86_64_JUMP_SLOT`, `R_X86_64_IRELATIVE` (ifunc resolvers run before the final
  segment permissions are set) and `R_X86_64_COPY`. `R_X86_64_NONE` entries are skipped. Any
  other type aborts the load with an error.
- The tables are located through `DT_RELA`/`DT_RELASZ` and `DT_JMPREL`/`DT_PLTRELSZ`, with
  the section headers as a fallback. The dynamic section wins when both are present.
- Symbols are resolved against the target's `DT_NEEDED` libraries and the host process.
  Weak undefined symbols resolve to `0`. A failed resolution aborts the load unless
  `--ignore_errors` is given, which leaves the GOT slot untouched.
- Packed relative relocations (`DT_RELR`) are applied. `-r` does not list them.
- Binding is eager: every relocation is applied before the jump.
- After a `COPY` relocation, references to the symbol from the loaded libraries are
  redirected to the target's copy.

### Startup state

- A manufactured stack with `argv`, `envp` and `auxv`. The `auxv` carries the target's own
  `AT_PHDR`, `AT_PHNUM`, `AT_PHENT`, `AT_ENTRY`, `AT_PAGESZ`, `AT_RANDOM` and `AT_EXECFN`,
  and the host's values for the process-wide entries (vDSO base, hardware capabilities,
  user and group ids, and so on).
- A stack guard page and `PT_GNU_STACK` handling.
- Segment permissions come from the program headers. Text relocations work because every
  segment is still writable while the ordinary relocations are written, and the permissions are
  applied afterwards; `DT_FLAGS` and `DT_TEXTREL` are only printed by `-d`, not acted on.
- For a target with an interpreter (`PT_INTERP`), `PT_GNU_RELRO` is applied, pre-init and init
  functions (`DT_PREINIT_ARRAY`, `DT_INIT`, `DT_INIT_ARRAY`) run before the jump, and finalizers
  (`DT_FINI_ARRAY`, `DT_FINI`) run at exit. A static or static-PIE target does these itself.
- The process is set up as `execve` would leave it: signal dispositions are reset,
  descriptors marked close-on-exec are closed, and `comm` and `program_invocation_name`
  name the target.
- For a dynamically linked target, the unwind tables are registered with the host's unwinder
  before any of its code runs, so C++ exceptions work. They are found through
  `PT_GNU_EH_FRAME`; a target without it runs, but cannot catch exceptions.
- For a dynamically linked target, glibc's `__libc_stack_end` is pointed at the new stack, so
  that `pthread_getattr_np` describes that stack for the main thread.
- If a dynamically linked target calls `exit` through its own PLT, a built-in hook prints
  the status it exits with. Returning from `main` is not covered, because that call happens
  inside libc, and neither are `_exit` and fatal signals.

### Library search

- `DT_NEEDED` libraries are searched for in the directories of the target's `DT_RUNPATH`
  and `DT_RPATH`. `$ORIGIN` is expanded relative to the target's resolved path.
- `DT_RUNPATH` takes precedence over `DT_RPATH`, as in glibc. If a file has several entries
  of the same kind, all are processed and the last one wins.
- As in glibc, the directories in `LD_LIBRARY_PATH` are searched before the `DT_RUNPATH`
  directories, and after the `DT_RPATH` ones. Empty entries in `LD_LIBRARY_PATH` are ignored,
  where glibc reads them as the current directory.
- A file in one of those directories that `dlopen` rejects (a wrong ELF class, for example) is
  skipped and the search goes on.
- A library that is not found in those directories is left to the host's `dlopen`.
- These directories are used for the target's own `DT_NEEDED` entries only. The dependencies
  of those libraries are found by the host's `dlopen`, so unlike in glibc the target's
  `DT_RPATH` is not passed on to them.
- `$ORIGIN` is the only token expanded; `$LIB` and `$PLATFORM` are not.

### Files without section headers

- `elfboi` works from the program headers and the dynamic section, so files whose section
  headers have been removed (for example with `objcopy --strip-sections`) can be inspected.
  The section-header mode simply has nothing to print, and `-L` shows only the program headers.
- Where both sources are present, values from the dynamic section win over the section
  headers.
- The test suite covers header-less variants of several fixtures. The `pyelftools`
  reference cannot read them, so they are left out of the reference comparison.

## Testing

Run the suite with `ctest --test-dir build`. The tests fall into these groups:

- **Inspection:** `elfboi` is run on a fixture with each inspection flag (short and long
  form) and with all of them together, and must exit cleanly.
- **Exec:** the fixture is run quietly (`-q`) with `-E` and with `--exec`. Some also check its
  output.
- **Reference:** the output of `elfdump` is compared with a reference built on the
  `pyelftools` Python library.
- **Hook** and **patch:** a fixture is run with `--hook` or `--patch`, and the output is
  checked.
- **Messages and options:** the status line goes to `stderr` and `--quiet` removes it, an unknown
  option is rejected, and malformed files are rejected with the message the test expects.

[`tests/README.md`](tests/README.md) lists the fixtures, what is special about each one and which
groups it belongs to.

Expected failures are marked as such in the build, so the suite still passes:

- the `nok` fixtures: the library is not found, as intended
- `fixture_test_thread_local`: the target's own TLS block is not set up
- the `__headless` reference comparisons: `pyelftools` cannot read those files

## Differences from `execve` and `ld.so`

`elfboi` aims to leave the target in the state a normal `execve` plus `ld.so` would. These
are the known places where it does not:

- No `ld.so` handoff: the target is entered with a null `rtld_fini`. Shared-library
  finalizers still run at exit, from the host's own `ld.so`.
- The target is not in `ld.so`'s list of loaded objects, so libraries cannot bind to the
  symbols it exports (plugin callbacks or a replacement `malloc`, for example). Data with a
  `COPY` relocation is the exception.
- `/proc/self/exe` points at `elfboi`, not at the target, and `/proc/self/cmdline` shows
  `elfboi`'s command line. Programs that check their own identity this way, or through the
  host's `auxv`, refuse to run: the Rust coreutils that Ubuntu 26.04 installs by default are
  an example.
- TLS is borrowed from the host. The target's own `PT_TLS` block is not set up, so its
  `thread_local` data starts at zero, and TLS relocations (`DTPMOD64`, `DTPOFF64`,
  `TPOFF64`) are not supported. No room is reserved for the block either, so the target's
  thread-local accesses land on memory that is not its own and can crash it. The Rust
  standard library keeps its state in thread-locals, so Rust programs are likely to fail
  this way (`hyperfine` does, with a `SIGSEGV` once it starts a benchmark; `bat` segfaults,
  though that crash has not been traced to this issue for certain). A C program with
  no `PT_TLS` segment is not affected; `readelf -l` shows whether a target has one.
- Dynamically linked targets run on the host's libc and see the host's `auxv`. Only static
  targets get the one `elfboi` builds. The process also carries `elfboi`'s own C++ runtime
  next to the target's.
- Symbol binding is eager (no lazy binding), and symbol versions are ignored.
- For a `COPY`-relocated symbol, library references are redirected through their relocation
  tables only. Hidden or PC-relative references are not.
- `DT_DEBUG` is not provided.

## Known limitations

- Linux x86-64 with glibc only. Inspecting other architectures' ELF files is untested.
- Not for untrusted binaries: no sandboxing, and malformed input is not guaranteed to be
  rejected safely.
- `-r` resolves symbols through the host's `dlopen`/`dlsym`, so it only resolves what the
  host can load, and it runs the constructors of the libraries it loads.
- A hook has no signature check, and each hook `.so` holds a single target address, so one
  `.so` can hook one function.

## Project status

This is a personal project and I don't accept pull requests, but bug reports are welcome.

## License

Copyright (C) 2026 Ensio Bitti

`elfboi` is licensed under the GNU General Public License, version 3. See
[`LICENSE`](LICENSE).

The hooks in `src/hooks/` are not covered by it. They are released under CC0 1.0 (public
domain dedication), so you can copy them as a starting point for your own hooks. A hook you
write yourself against the `elfboi_init_hook` interface is your own work and is not covered
by the `elfboi` license, whatever license you give it.
