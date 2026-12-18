# Demo hooks

`elfboi` includes a few example hooks to get you started. Each one replaces a single function
that the target program imports, and most of them then call the real function, so the program
keeps working while you watch or change what it does. The hooks are described below with
examples that you can try out yourself.

Build `elfboi` and the hooks first:

```bash
cmake -B build && cmake --build build --target elfboi hooks
```

Run the examples from the root of the repository. The option is
`--hook function:library`, it goes before `-E`, and everything after the target's path is
passed to the target. `-q` keeps `elfboi`'s own messages out of the output.

Only calls that the target makes through its own PLT reach a hook. How hooking works, and how
to write your own hook starting from [`hook_template.cpp`](hook_template.cpp), is described
under [Function hooking](../../README.md#function-hooking) in the main README.

The outputs below are from one machine. Addresses, versions and the number of lines will
differ on yours.

## `hook_censor.so`

Source: [`hook_write.cpp`](hook_write.cpp)

Intercepts `write()`, checks the buffer against a blacklist and censors the words on it. Only
standard output is checked. The first two letters of a word stay and the rest become `*`, so
the output keeps its length. You can hook for example `cat` with it, and whatever `cat` prints
is censored according to the blacklist.

The example feeds `cat` a few of the banned words:

```bash
echo 66 75 63 6b 20 73 68 69 74 20 63 75 6e 74 20 62 69 74 63 68 20 63 6f \
    63 6b 20 64 69 63 6b 20 62 61 73 74 61 72 64 0a \
    | xxd -r -p \
    | ./build/bin/elfboi -q --hook write:./build/lib/hook_censor.so -E "$(command -v cat)"
```

Output:

```text
fu** sh** cu** bi*** co** di** ba*****
```

The matching is deliberately simple. It is case-sensitive, it also matches inside longer
words, and each `write()` call is checked on its own, so a word split between two calls gets
through.

## `hook_crypto.so`

Source: [`hook_EVP_EncryptUpdate.cpp`](hook_EVP_EncryptUpdate.cpp)

Intercepts `EVP_EncryptUpdate()` and prints the cleartext message to standard output before
calling the actual cipher routine. The hook sees the data as the program hands it to OpenSSL,
so the choice of cipher and key makes no difference. It is built only if the OpenSSL
development files are installed.

The `tests` directory has a sample program that calls `EVP_EncryptUpdate()` to encrypt a
character buffer. Compile it:

```bash
clang++ -std=c++23 tests/test_crypto.cpp -lssl -lcrypto
```

Run it with the hook installed, and the hook prints the message before it is encrypted:

```bash
./build/bin/elfboi -q --hook EVP_EncryptUpdate:./build/lib/hook_crypto.so -E ./a.out
```

Output:

```text
CLEARTEXT = Couple-Laugh-Arrangement-Held-Bus3
encryption done!
```

## `hook_exit.so`

Source: [`hook_exit.cpp`](hook_exit.cpp)

Intercepts `exit()`, prints a message with the exit status, then calls the real `exit()`. It
takes the place of `elfboi`'s built-in exit hook.

```bash
./build/bin/elfboi -q --hook exit:./build/lib/hook_exit.so -E "$(command -v readelf)" --version
```

Output:

```text
GNU readelf (GNU Binutils) 2.44
...
Exiting via external hook (0).
```

## `hook_freeze.so`

Source: [`hook_clock_gettime.cpp`](hook_clock_gettime.cpp)

Intercepts `clock_gettime()`, calls the real `clock_gettime()`, then changes the returned
seconds so that it is always Christmas Eve.

```bash
./build/bin/elfboi -q --hook clock_gettime:./build/lib/hook_freeze.so -E "$(command -v date)" -u
```

Output:

```text
Thu Dec 24 11:59:00 PM UTC 2026
```

## `hook_memcpy.so`

Source: [`hook_memcpy_print.cpp`](hook_memcpy_print.cpp)

Intercepts `memcpy()`, prints the number of bytes being copied with the source and destination
addresses, then calls the real `memcpy()`. The example sorts 100000 shuffled numbers:

```bash
seq 100000 \
    | shuf \
    | ./build/bin/elfboi -q --hook memcpy:./build/lib/hook_memcpy.so -E "$(command -v sort)" \
    | head
```

Output:

```text
>>> COPYING 12 bytes 0x000062289d56f930 -> 0x0000782b9ac1d2f0 <<<
>>> COPYING 12 bytes 0x000062289d56f950 -> 0x0000782b9ac1d2f0 <<<
1
10
100
1000
10000
100000
10001
10002
```

The hook's lines and `sort`'s output share standard output, so `head` shows some of each.

## `hook_mmap.so`

Source: [`hook_mmap.cpp`](hook_mmap.cpp)

Intercepts `mmap()`, prints the arguments and follows through with the real `mmap()` call.

A good target for it is `elfboi` itself. In this example the outer `elfboi` hooks an inner one,
which loads `readelf`, so you can watch a loader at work:

```bash
./build/bin/elfboi -q --hook mmap:./build/lib/hook_mmap.so -E ./build/bin/elfboi -E "$(command -v readelf)"
```

Output (shortened):

```text
>>> hello from hook_function <<<
MMAP(): addr = 0x0000000000000000, length = 0xccb70, prot = R, flags = 2
>>> hello from hook_function <<<
MMAP(): addr = 0x0000000000000000, length = 0xd1000, prot = RW, flags = 34
>>> hello from hook_function <<<
MMAP(): addr = 0x0000000000000000, length = 0x145ae0, prot = R, flags = 2
>>> hello from hook_function <<<
MMAP(): addr = 0x0000000000000000, length = 0x38e290, prot = R, flags = 2
...
Exit hook: hooker_exit() -> exit() : GOT rewrite 0x000079479c6ac6e0 -> 0x000079479c4f2300 *ACTIVE*
>>> hello from hook_function <<<
MMAP(): addr = 0x0000000000000000, length = 0x801000, prot = RW, flags = 34
<:-) --> Jumping...
Usage: readelf <option(s)> elf-file(s)
Display information about the contents of ELF format files
```

Flags `2` is `MAP_PRIVATE`: the inner `elfboi` mapping a file in order to read it. Flags `34`
adds `MAP_ANONYMOUS`: fresh memory. Here that is the space for `readelf`'s image (`0xd1000`
bytes) and, just before the jump, its new stack with a guard page (`0x801000`, which is 8 MiB
plus one page). The libraries that the host's `dlopen` loads are not listed, because `ld.so`
does not call `mmap` through the inner `elfboi`'s PLT.

## `hook_root.so`

Source: [`hook_geteuid.cpp`](hook_geteuid.cpp)

Intercepts `geteuid()`, skips the call-through and returns 0. Try it with `whoami` to give
yourself a fake root identity:

```bash
./build/bin/elfboi -q --hook geteuid:./build/lib/hook_root.so -E "$(command -v whoami)"
```

Output:

```text
root
```

Unfortunately this is for show only and not a real privilege escalation.
