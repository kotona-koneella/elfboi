// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Ensio Bitti
#include <algorithm>
#include <array>
#include <bit>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <limits>
#include <optional>
#include <print>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <dlfcn.h>
#include <elf.h>
#include <fcntl.h>
#include <link.h>
#include <unistd.h>
#include <sys/auxv.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/random.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/types.h>

#include "elf_file.hpp"
#include "output.hpp"


namespace {
    uint64_t g_exit_addr = 0;
    bool g_thrown{false};

    // align address to pagesize (round down) w/ fallback if non power of 2 pagesize
    size_t align_down(size_t addr, size_t p_align = 0) {
        p_align = std::max(std::has_single_bit(p_align) ? p_align : static_cast<size_t>(getpagesize()), static_cast<size_t>(getpagesize()));

        return addr & ~(p_align - 1);
    }


    // align address to pagesize (round up) w/ fallback if non power of 2 pagesize
    size_t align_up(size_t addr, size_t p_align = 0) {
        p_align = std::max(std::has_single_bit(p_align) ? p_align : static_cast<size_t>(getpagesize()), static_cast<size_t>(getpagesize()));

        return (addr + p_align - 1) & ~(p_align - 1);
    }


    int load_lib_phdrs(struct dl_phdr_info* info, size_t /* unused */, void* data) {
        auto* out = static_cast<std::vector<ElfFile::phdr_info>*>(data);

        out->push_back({
                    .addr = info->dlpi_addr,
                    .phdr = info->dlpi_phdr,
                    .phnum = info->dlpi_phnum,
                    .libname = std::string(info->dlpi_name)
                });

        return 0;
    }


    // default exit hook function
    void hooker_exit(int status) {
        output::msg(output::msg_type::EB_SYS, "<-- Program returned with status = {} on {:%F %T %Z}", status, std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()));

        reinterpret_cast<void(*)(int)>(g_exit_addr)(status);
    }
}


void ElfFile::run_fini_funcs() {
    if (!g_thrown) {
        for (auto fini : fini_funcs) {
            reinterpret_cast<void(*)()>(fini)();
        }
    } else {
        return;
    }
}


ElfFile::ElfFile(const char* fname) : file_map(fname, PROT_READ, MAP_PRIVATE) {
    std::array<unsigned char, EI_NIDENT> e_ident{};
    std::memcpy(e_ident.data(), file_map.get_ptr(), EI_NIDENT);

    if (static_cast<unsigned int>(e_ident[EI_CLASS]) != ELFCLASS64) {
        throw std::runtime_error(std::format("unsupported ELF class: e_ident[EI_CLASS] = {}", e_ident[EI_CLASS]));
    }

    if (static_cast<unsigned int>(e_ident[EI_DATA]) == ELFDATA2LSB) {
        // little endian
    } else if (static_cast<unsigned int>(e_ident[EI_DATA]) == ELFDATA2MSB) {
        throw std::runtime_error("ELFDATA2MSB not supported :(");
    } else {
        throw std::runtime_error(std::format("malformed file: e_ident[EI_DATA] = {}", static_cast<unsigned int>(e_ident[EI_DATA])));
    }

    if (std::memcmp(e_ident.data(), ELFMAG, sizeof(uint32_t)) == 0) {
        parse_elf_header();
        parse_section_headers();
        parse_program_headers();
        parse_dynamic_entries();
    } else {
        throw std::runtime_error("no ELF magic found!");
    }
}


ElfFile::memory_map::memory_map(const char* fname, int prot, int flags) : file_name(fname) {
    // file-backed allocator
    const int fd = open(fname, O_RDONLY);

    if (fd < 0) {
        throw std::runtime_error(std::format("failed to open file: {}, errno = {}", fname, errno));
    }

    const struct unwind {
        int fd;
        ~unwind() {
            close(fd);
        }
    } unwind_fd{fd};

    struct stat sbuf{};
    if (fstat(fd, &sbuf) == -1) {
        throw std::runtime_error(std::format("fstat() failed @ {}, errno = {}", __func__, errno));
    }

    size = static_cast<size_t>(sbuf.st_size);

    if (size < EI_NIDENT) {
        throw std::runtime_error("file is WAY too small!");
    }

    ptr = mmap(nullptr, size, prot, flags, fd, 0);

    if (ptr == MAP_FAILED) {
        throw std::runtime_error(std::format("mmap() failed @ {}, errno = {}", __func__, errno));
    }
}


ElfFile::memory_map::memory_map(size_t map_size) : ptr(mmap(nullptr, map_size, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0)), size(map_size) {
    // memory allocator
    if (ptr == MAP_FAILED) {
        throw std::runtime_error(std::format("mmap() failed @ {}, errno = {}", __func__, errno));
    }
}


ElfFile::memory_map::memory_map(size_t map_addr, size_t map_size) : ptr(mmap(reinterpret_cast<void*>(map_addr), map_size, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE | MAP_FIXED_NOREPLACE, -1, 0)), size(map_size) {
    // memory allocator with fixed address
    if (ptr == MAP_FAILED) {
        throw std::runtime_error(std::format("mmap() failed @ {}, errno = {}", __func__, errno));
    }
}


ElfFile::memory_map::~memory_map() {
    if (get_ptr() != nullptr) {
        try {
            if (munmap(ptr, size) == -1) {
                output::msg(output::msg_type::EB_WARN, "munmap() failed @ {}, errno = {}", __func__, errno);
            }
        } catch (...) {}    // NOLINT(bugprone-empty-catch)
    }
}


void* ElfFile::memory_map::get_ptr() const {
    return ptr;
}


void ElfFile::memory_map::release_ptr() {
    ptr = nullptr;
}


size_t ElfFile::memory_map::get_size() const {
    return size;
}


const std::string& ElfFile::memory_map::get_fname() const {
    if (!file_name.has_value()) {
        static const std::string empty;
        return empty;
    }

    return *file_name;
}


ElfFile::memory_map::memory_map(ElfFile::memory_map&& other) noexcept : ptr(other.ptr), size(other.size), file_name(std::move(other.file_name)) {
    other.ptr = nullptr;
}


ElfFile::memory_map& ElfFile::memory_map::operator=(ElfFile::memory_map&& other) noexcept {
    if (this == &other) { return *this; }
    if (get_ptr() != nullptr) {
        try {
            if (munmap(get_ptr(), get_size()) == -1) {
                std::println(stderr, "munmap() failed @ {}, errno = {}", __func__, errno);
            }
        } catch (...) {}    // NOLINT(bugprone-empty-catch)
    }
    ptr = other.ptr;
    size = other.size;
    file_name = std::move(other.file_name);
    other.ptr = nullptr;
    return *this;
}


// check if range is within filesize limits
void* ElfFile::memory_map::at(size_t offset, size_t len) const {
    if (offset <= size && len <= size - offset) {
        return static_cast<char*>(ptr) + offset;
    }

    throw std::runtime_error(std::format("malformed file: offset = {:#0x} len = {:#0x} fsize = {:#0x}", offset, len, size));
}


// route file reads through here for automatic bounds checking
template<class T>
T ElfFile::read(size_t offset) const {
    T out{};

    std::memcpy(&out, file_map.at(offset, sizeof(T)), sizeof(T));

    return out;
}


void ElfFile::parse_elf_header() {
    const auto* ehdr = reinterpret_cast<const Elf64_Ehdr*>(file_map.at(0, sizeof(Elf64_Ehdr)));
    ph_off = ehdr->e_phoff;
    ph_num = ehdr->e_phnum;
    ph_entsize = ehdr->e_phentsize;
    sh_off = ehdr->e_shoff;
    sh_num = ehdr->e_shnum;
    sh_entsize = ehdr->e_shentsize;
    entry = ehdr->e_entry;
    Elf64_Shdr sect_header;

    if (ph_off > file_map.get_size()) {
        throw std::runtime_error(std::format("malformed file: ph_off = {} oversized", ph_off));
    }
    if (sh_off > file_map.get_size()) {
        throw std::runtime_error(std::format("malformed file: sh_off = {} oversized", sh_off));
    }

    if (sh_num == 0 && sh_off > 0) {
        sh_num = 1;
        sh_num = get_shdr64(0).sh_size;
        if (sh_num < SHN_LORESERVE) {
            throw std::runtime_error(std::format("malformed file: sh_num = 0, sh_size = {}", sh_num));
        }
    }
    if (ph_num == PN_XNUM) {
        if (sh_num == 0) {
            throw std::runtime_error(std::format("malformed file: ph_num = {}, sh_num = {}", PN_XNUM, sh_num));
        }
        if (sh_off == 0) {
            throw std::runtime_error(std::format("malformed file: sh_off = {}, sh_num = {}", sh_off, sh_num));
        }
        ph_num = get_shdr64(0).sh_info;
        if (ph_num < PN_XNUM) {
            throw std::runtime_error(std::format("malformed file: ph_num = {}, sh_info = {}", PN_XNUM, ph_num));
        }
    }

    if (sh_num > 0) {
        if (sh_entsize != sizeof(Elf64_Shdr)) {
            throw std::runtime_error(std::format("malformed file: sh_entsize = {}", sh_entsize));
        }

        if (ehdr->e_shstrndx == SHN_XINDEX) {
            Elf64_Shdr shdr = get_shdr64(0);
            if (shdr.sh_link < SHN_LORESERVE) {
                throw std::runtime_error(std::format("malformed file: sh_num = {}, sh_link = {}", sh_num, shdr.sh_link));
            }
            sect_header = get_shdr64(shdr.sh_link);
        } else if (ehdr->e_shstrndx >= SHN_LORESERVE) {
            throw std::runtime_error(std::format("malformed file: e_shstrndx = {}", ehdr->e_shstrndx));
        } else {
            sect_header = get_shdr64(ehdr->e_shstrndx);
        }

        sect_strtab_offset = sect_header.sh_offset;
        sect_strtab_size = sect_header.sh_size;
    }
    if (ph_num > 0 && ph_entsize != sizeof(Elf64_Phdr)) {
        throw std::runtime_error(std::format("malformed file: ph_entsize = {}", ph_entsize));
    }

    if (ph_entsize > 0 && ph_num > (file_map.get_size() - ph_off) / ph_entsize) {
        throw std::runtime_error(std::format("malformed file: ph_num = {} oversized", ph_num));
    }
    if (sh_entsize > 0 && sh_num > (file_map.get_size() - sh_off) / sh_entsize) {
        throw std::runtime_error(std::format("malformed file: sh_num = {} oversized", sh_num));
    }
}


void ElfFile::parse_section_headers() {
    for (size_t sect_idx = 0; sect_idx < sh_num; sect_idx++) {
        Elf64_Shdr shdr = get_shdr64(sect_idx);

        switch(shdr.sh_type) {
            case SHT_SYMTAB: {
                symtab_offset = shdr.sh_offset;
                symtab_size = shdr.sh_size;
                if (shdr.sh_entsize == sizeof(Elf64_Sym)) {
                    symtab_entsize = shdr.sh_entsize;
                } else {
                    throw std::runtime_error(std::format("malformed file: symbol table etry size = {}", shdr.sh_entsize));
                }
                Elf64_Shdr strtab_hdr = get_shdr64(shdr.sh_link);
                symtab_strtab_offset = strtab_hdr.sh_offset;
                symtab_strtab_size = strtab_hdr.sh_size;
                break;
            }

            case SHT_DYNSYM: {
                dynsym_offset = shdr.sh_addr;
                dynsym_size = shdr.sh_size;
                dynsym_entsize = shdr.sh_entsize;
                Elf64_Shdr strtab_hdr = get_shdr64(shdr.sh_link);
                dynstr_offset = strtab_hdr.sh_addr;
                dynstr_size = strtab_hdr.sh_size;
                break;
            }

            case SHT_RELA: {
                if (get_section_name(shdr.sh_name) == ".rela.dyn") {
                    reloc_offset = shdr.sh_addr;
                    reloc_size = shdr.sh_size;
                } else if(get_section_name(shdr.sh_name) == ".rela.plt") {
                    jmprel_offset = shdr.sh_addr;
                    jmprel_size = shdr.sh_size;
                }
                break;
            }

            default:
                break;
        }
    }
}


void ElfFile::parse_program_headers() {
    sgmt_addr_min = std::numeric_limits<size_t>::max();
    sgmt_addr_max = 0;

    for (size_t phdr_idx = 0; phdr_idx < ph_num; phdr_idx++) {
        auto phdr = read<Elf64_Phdr>(ph_off + (phdr_idx * ph_entsize));
        switch (phdr.p_type) {
            case PT_DYNAMIC: {
                dyn_sec_offset = phdr.p_offset;
                dyn_sec_size = phdr.p_filesz;

                pt_dynamic.push_back(phdr);
                break;
            }

            case PT_LOAD: {
                sgmt_addr_min = std::min(sgmt_addr_min, phdr.p_vaddr);
                sgmt_addr_max = std::max(sgmt_addr_max, phdr.p_vaddr + phdr.p_memsz);

                pt_load.push_back(phdr);
                break;
            }

            case PT_GNU_RELRO: {
                relro = phdr;
                break;
            }

            case PT_GNU_STACK: {
                gnu_stack = phdr;
                break;
            }

            case PT_INTERP: {
                is_static = false;
                break;
            }

            case PT_PHDR: {
                if (!pt_phdr.addr && !pt_phdr.size) {
                    pt_phdr.addr = phdr.p_vaddr;
                    pt_phdr.size = phdr.p_memsz;
                } else {
                    throw std::runtime_error("malformed file: second PT_PHDR found!");
                }
                break;
            }

            default:
                break;
        }
    }
}


void ElfFile::parse_dynamic_entries() {
    needed_offset = {};
    num_dyn_entries = 0;
    std::vector<std::string> dt_rpath{};
    std::vector<std::string> dt_runpath{};
    std::optional<uint64_t> rpath_val;
    std::optional<uint64_t> runpath_val;
    std::optional<size_t> dyn_reloc_offset;
    std::optional<size_t> dyn_reloc_size;
    std::optional<size_t> dyn_jmprel_offset;
    std::optional<size_t> dyn_jmprel_size;
    std::optional<size_t> dyn_dynstr_offset;
    std::optional<size_t> dyn_dynstr_size;
    std::optional<size_t> dyn_dynsym_offset;
    std::optional<size_t> dyn_dynsym_size;
    std::optional<size_t> dyn_dynsym_entsize;
    addr_plus_sz dt_relr_temp;
    std::optional<size_t> dt_relrent_temp;

    if (dyn_sec_offset && dyn_sec_size) {
        file_map.at(*dyn_sec_offset, *dyn_sec_size);
        for (size_t dyn_idx = 0; dyn_idx < (*dyn_sec_size / sizeof(Elf64_Dyn)); dyn_idx++) {

            auto dyn_entry = read<Elf64_Dyn>(*dyn_sec_offset + (dyn_idx * sizeof(Elf64_Dyn)));

            switch(dyn_entry.d_tag) {
                case DT_NULL: {
                    num_dyn_entries = ++dyn_idx;
                    goto loop_finish;
                } // DT_NULL

                case DT_STRTAB: {
                    dyn_dynstr_offset = dyn_entry.d_un.d_val;
                    break;
                } // DT_STRTAB

                case DT_STRSZ: {
                    dyn_dynstr_size = dyn_entry.d_un.d_val;
                    break;
                } // DT_STRSZ

                case DT_RELA: {
                    dyn_reloc_offset = dyn_entry.d_un.d_val;
                    break;
                } // DT_RELA

                case DT_RELASZ: {
                     dyn_reloc_size = dyn_entry.d_un.d_val;
                    break;
                } // DT_RELA

                case DT_JMPREL: {
                    dyn_jmprel_offset = dyn_entry.d_un.d_val;
                    break;
                } // DT_JMPREL

                case DT_PLTRELSZ: {
                    dyn_jmprel_size = dyn_entry.d_un.d_val;
                    break;
                } // DT_PLTRELSZ

                case DT_NEEDED: {
                    needed_offset.push_back(dyn_entry.d_un.d_val);
                    break;
                } // DT_NEEDED

                case DT_HASH: {
                    const Elf64_Phdr phdr= get_load_segment(dyn_entry.d_un.d_ptr);
                    const size_t d_val = vaddr2offset(dyn_entry.d_un.d_ptr);
                    std::array<uint32_t, 2> hash_start{};
                    std::memcpy(&hash_start, file_map.at(d_val, 2 * sizeof(uint32_t)), sizeof(hash_start));
                    const size_t nbucket = hash_start[0];
                    const size_t nchain = hash_start[1];

                    size_t hash_bytes{};
                    if ((phdr.p_vaddr + phdr.p_filesz) >= dyn_entry.d_un.d_ptr) {
                        hash_bytes = (phdr.p_vaddr + phdr.p_filesz) - dyn_entry.d_un.d_ptr;
                        if (hash_bytes < 2 * sizeof(uint32_t)) {
                            throw std::runtime_error("malformed file: DT_HASH too small!");
                        }
                        hash_bytes -= 2 * sizeof(uint32_t);

                        if ((nbucket * sizeof(uint32_t)) + (nchain * sizeof(uint32_t)) > hash_bytes) {
                            throw std::runtime_error("malformed file: DT_HASH too small!");
                        }
                    } else {
                        throw std::runtime_error("malformed file: DT HASH is too big!!");
                    }

                    dyn_dynsym_size = nchain * sizeof(Elf64_Sym);
                    break;
                } // DT_HASH

                case DT_GNU_HASH: {
                    const Elf64_Phdr phdr = get_load_segment(dyn_entry.d_un.d_ptr);
                    auto d_val = vaddr2offset(dyn_entry.d_un.d_ptr);
                    std::array<uint32_t, 4> hash_start{};
                    std::memcpy(&hash_start, file_map.at(d_val, 4 * sizeof(uint32_t)), sizeof(hash_start));
                    // hash_tab[0] = nbuckets, hash_tab[1] = symoffset, hash_tab[2] = bloom_size
                    size_t hash_bytes{};
                    const size_t nbuckets = hash_start[0];
                    const size_t sym_offset = hash_start[1];
                    const size_t bloom_size = hash_start[2];

                    if ((phdr.p_vaddr + phdr.p_filesz) >= dyn_entry.d_un.d_ptr) {
                        hash_bytes = (phdr.p_vaddr + phdr.p_filesz) - dyn_entry.d_un.d_ptr;
                        if (hash_bytes < 4 * sizeof(uint32_t)) {
                            throw std::runtime_error("malformed file: DT_GNU_HASH too small!");
                        }
                        hash_bytes -= 4 * sizeof(uint32_t);

                        if (bloom_size * sizeof(uint64_t) > hash_bytes) {
                            throw std::runtime_error("malformed file: DT_GNU_HASH too small!");
                        }
                        hash_bytes -= bloom_size * sizeof(uint64_t);

                        if (nbuckets * sizeof(uint32_t) > hash_bytes) {
                            throw std::runtime_error("malformed file: DT_GNU_HASH too small!");
                        }
                        hash_bytes -= nbuckets * sizeof(uint32_t);
                    } else {
                        throw std::runtime_error("malformed file: DT_GNU_HASH out of range!");
                    }

                    const size_t buckets = d_val + (4 * sizeof(uint32_t)) + (bloom_size * sizeof(uint64_t));
                    const size_t chains = d_val + (4 * sizeof(uint32_t)) + (bloom_size * sizeof(uint64_t)) + (nbuckets * sizeof(uint32_t));

                    size_t num_symbols = 0;
                    for (size_t idx = 0; idx < nbuckets; idx++) {
                        const size_t cand_bucket = read<uint32_t>(buckets + (idx * sizeof(uint32_t)));
                        num_symbols = std::max(cand_bucket, num_symbols);
                    }

                    size_t chain_idx{};
                    if (sym_offset <= num_symbols) {
                        chain_idx = num_symbols - sym_offset;

                        if ((chain_idx + 1) * sizeof(uint32_t) > hash_bytes) {
                            throw std::runtime_error("malformed file: DT_GNU_HASH out of range!");
                        }
                        hash_bytes -= chain_idx * sizeof(uint32_t);

                        while ((read<uint32_t>(chains + (chain_idx * sizeof(uint32_t))) & 0x1) != 1) {
                            chain_idx++;
                            hash_bytes -= sizeof(uint32_t);
                            if (hash_bytes < sizeof(uint32_t)) {
                                throw std::runtime_error("malformed file: DT_GNU_HASH out of range!");
                            }
                        }
                        num_symbols = sym_offset + chain_idx + 1;
                    } else {
                        num_symbols = sym_offset;
                    }

                    dyn_dynsym_size = num_symbols * sizeof(Elf64_Sym);

                    break;
                } // DT_GNU_HASH

                case DT_SYMTAB: {
                    dyn_dynsym_offset = dyn_entry.d_un.d_ptr;
                    break;
                } // DT_SYMTAB

                case DT_SYMENT: {
                    dyn_dynsym_entsize = dyn_entry.d_un.d_ptr;
                    break;
                } // DT_SYMENT

                case DT_RPATH: {
                    rpath_val = dyn_entry.d_un.d_val;
                    break;
                } // DT_RPATH

                case DT_RUNPATH: {
                    runpath_val = dyn_entry.d_un.d_val;
                    break;
                } // DT_RUNPATH

                case DT_INIT: {
                    dt_init.addr = dyn_entry.d_un.d_val;
                    break;
                } // DT_INIT

                case DT_INIT_ARRAY: {
                    dt_init_array.addr = dyn_entry.d_un.d_val;
                    break;
                } // DT_INIT_ARRAY

                case DT_INIT_ARRAYSZ: {
                    dt_init_array.size = dyn_entry.d_un.d_val;
                    break;
                } // DT_INIT_ARRAYSZ

                case DT_PREINIT_ARRAY: {
                    dt_preinit.addr = dyn_entry.d_un.d_val;
                    break;
                } // DT_PRENIIT_ARRAY

                case DT_PREINIT_ARRAYSZ: {
                    dt_preinit.size = dyn_entry.d_un.d_val;
                    break;
                } // DT_PREINIT_ARRAYSZ

                case DT_FINI: {
                    dt_fini.addr = dyn_entry.d_un.d_val;
                    break;
                } // DT_FINI

                case DT_FINI_ARRAY: {
                    dt_fini_array.addr = dyn_entry.d_un.d_val;
                    break;
                } // DT_FINI_ARRAY

                case DT_FINI_ARRAYSZ: {
                    dt_fini_array.size = dyn_entry.d_un.d_val;
                    break;
                } // DT_FINI_ARRAYSZ

                case DT_RELR: {
                    dt_relr_temp.addr = dyn_entry.d_un.d_val;
                    break;
                } // DT_RELR

                case DT_RELRSZ: {
                    dt_relr_temp.size = dyn_entry.d_un.d_val;
                    break;
                } // DT_RELRSZ

                case DT_RELRENT: {
                    dt_relrent_temp = dyn_entry.d_un.d_val;
                    break;
                } // DT_RELRENT

                default:
                    break;
            }
        }
        loop_finish:

        if (dyn_reloc_offset && dyn_reloc_size) {
            reloc_offset = dyn_reloc_offset;
            reloc_size = dyn_reloc_size;
        }

        if (dyn_jmprel_offset && dyn_jmprel_size) {
            jmprel_offset = dyn_jmprel_offset;
            jmprel_size = dyn_jmprel_size;
        }

        if (dyn_dynsym_offset && dyn_dynsym_size && dyn_dynsym_entsize) {
            dynsym_offset = *dyn_dynsym_offset;
            dynsym_size = *dyn_dynsym_size;
            dynsym_entsize = *dyn_dynsym_entsize;
        }

        if (dynsym_entsize && *dynsym_entsize != sizeof(Elf64_Sym)) {
            throw std::runtime_error(std::format("malformed file: dynsym entry size = {}", *dynsym_entsize));
        }

        if (dyn_dynstr_offset && dyn_dynstr_size) {
            dynstr_offset = *dyn_dynstr_offset;
            dynstr_size = *dyn_dynstr_size;
        }

        if (dt_relr_temp.addr && dt_relr_temp.size) {
            file_map.at(vaddr2offset(*(dt_relr_temp.addr)), *(dt_relr_temp.size));

            if (dt_relrent_temp && dt_relrent_temp != sizeof(Elf64_Relr)) {
                throw std::runtime_error(std::format("malformed file: DT_RELRENT = {}", *dt_relrent_temp));
            }

            if ((*(dt_relr_temp.size) % sizeof(Elf64_Relr)) != 0) {
                throw std::runtime_error(std::format("malformed file: DT_RELRSZ = {}", *(dt_relr_temp.size)));
            }

            dt_relr.addr = *(dt_relr_temp.addr);
            dt_relr.size = *(dt_relr_temp.size);
        } else {
            if (!dt_relr_temp.addr && dt_relr_temp.size) {
                throw std::runtime_error("malformed file: DT_RELR missing!");
            }

            if (!dt_relr_temp.size && dt_relr_temp.addr) {
                throw std::runtime_error("malformed file: DT_RELRSZ missing!");
            }
        }

        if (rpath_val) { dt_rpath = parse_path_list(std::string(get_dyn_string(*rpath_val))); };
        if (runpath_val) {
            const char* ld_path_str = getenv("LD_LIBRARY_PATH");
            std::vector<std::string> ld_path{};
            if (ld_path_str != nullptr) {
                ld_path = parse_path_list(ld_path_str);
            }

            dt_runpath = parse_path_list(get_dyn_string(*runpath_val));
            dt_runpath.insert(dt_runpath.begin(), ld_path.begin(), ld_path.end());
        };

        rpath = !dt_rpath.empty() ? std::optional<std::vector<std::string>>(dt_rpath) : std::nullopt;
        rpath = !dt_runpath.empty() ? dt_runpath : rpath;
    }
}


std::vector<std::string> ElfFile::parse_path_list(std::string_view tmp_str) const {
    std::vector<std::string> out{};

    const std::filesystem::path target_path(std::string(file_map.get_fname()));
    const std::string path_str = std::filesystem::canonical(target_path).parent_path().native();

    size_t old_idx = 0;
    while (old_idx != std::string::npos) {
        size_t new_idx = tmp_str.find(':', old_idx);
        std::string token(tmp_str.substr(old_idx, new_idx - old_idx));
        const std::array words = { std::string("${ORIGIN}"), std::string("$ORIGIN") };

        if (!token.empty()) {
            for (const auto& match : words) {
                size_t rep_loc = 0;
                while (rep_loc != std::string::npos) {
                    const size_t new_loc = token.find(match, rep_loc);

                    if (new_loc == std::string::npos) {
                        break;
                    }

                    token.replace(new_loc, match.size(), path_str);
                    rep_loc = new_loc + path_str.size();
                }
            }
            out.push_back(token);
        }

        if (new_idx == std::string::npos) {
            break;
        }

        old_idx = ++new_idx;
    }

    return out;
}


Elf64_Ehdr ElfFile::get_ehdr64() const {
    return read<Elf64_Ehdr>(0);
}


Elf64_Phdr ElfFile::get_phdr64(size_t index) const {
    if (index >= ph_num) { throw std::runtime_error(std::format("index out of bounds: ph_num = {} <= {}", ph_num, index)); }

    return read<Elf64_Phdr>(ph_off + (index * ph_entsize));
}


Elf64_Shdr ElfFile::get_shdr64(size_t index) const {
    if (index >= sh_num) { throw std::runtime_error(std::format("index out of bounds: sh_num = {} <= {}", sh_num, index)); }

    return read<Elf64_Shdr>(sh_off + (index * sh_entsize));
}


size_t ElfFile::get_sym64_num() const {
    if (symtab_entsize && *symtab_entsize != 0) {
        if (symtab_size) {
            return (*symtab_size / *symtab_entsize);
        }
        return 0;
    }
    return 0;
}


size_t ElfFile::get_dyn_sym64_num() const {
    if (dynsym_entsize && *dynsym_entsize != 0) {
        if (dynsym_size) {
            return (*dynsym_size / *dynsym_entsize);
        }
        return 0;
    }
    return 0;
}


Elf64_Sym ElfFile::get_sym64(size_t sym_idx) const {
    if (sym_idx >= get_sym64_num()) {
        throw std::runtime_error(std::format("symbol index out of bounds: idx = {} symbols = {}", sym_idx, get_sym64_num()));
    }

    if (symtab_offset && symtab_entsize) {
        return read<Elf64_Sym>(*symtab_offset + (sym_idx * *symtab_entsize));
    }

    throw std::runtime_error("symbol table not found!");
}

uintptr_t ElfFile::vaddr2offset(uintptr_t vaddr) const {
    const Elf64_Phdr phdr = get_load_segment(vaddr);
    return phdr.p_offset + (vaddr - phdr.p_vaddr);
}


Elf64_Sym ElfFile::get_dyn_sym64(size_t sym_idx) const {
    if (sym_idx >= get_dyn_sym64_num()) {
        throw std::runtime_error(std::format("dynamic symbol index out of bounds: idx = {} symbols = {}", sym_idx, get_dyn_sym64_num()));
    }

    if (dynsym_offset && dynsym_entsize) {
        return read<Elf64_Sym>(vaddr2offset(*dynsym_offset + (sym_idx * *dynsym_entsize)));
    }

    throw std::runtime_error("dynamic symbol table not found!");
}


size_t ElfFile::get_program_count() const {
    return ph_num;
}


size_t ElfFile::get_section_count() const {
    return sh_num;
}


std::string_view ElfFile::get_section_name(size_t sh_name) const {
    return get_string_from_table(sect_strtab_offset, sect_strtab_size, sh_name);
}


std::string_view ElfFile::get_symbol_name(size_t st_name) const {
    if (symtab_strtab_offset && symtab_strtab_size) {
        return get_string_from_table(*symtab_strtab_offset, *symtab_strtab_size, st_name);
    }

    return {};
}


std::string_view ElfFile::get_string_from_table(size_t strtab_offset, size_t strtab_size, size_t sh_name) const {
    if (sh_name >= strtab_size) {
        throw std::runtime_error(std::format("malformed file: sh_name = {} strtab_size = {}", sh_name, strtab_size));
    }

    const char* start = static_cast<const char*>(file_map.at(strtab_offset, strtab_size)) + sh_name;
    const char* next_nul_char = reinterpret_cast<const char*>(std::memchr(start, '\0', strtab_size - sh_name));
    if (next_nul_char == nullptr) {
        throw std::runtime_error("NULL pointer encountered!");
    }

    return {std::string_view(start, next_nul_char - start)};
}


Elf64_Phdr ElfFile::get_load_segment(size_t vaddr) const {
    for (const auto& phdr : pt_load) {
        if ((phdr.p_vaddr <= vaddr) && (phdr.p_filesz > vaddr - phdr.p_vaddr)) {
            return phdr;
        }
    }

    throw std::runtime_error(std::format("malformed file: no PT_LOAD segment for virtual address {:#0x}", vaddr));
}


std::string_view ElfFile::get_dyn_string(size_t d_ptr) const {
    if (dynstr_offset && dynstr_size) {
        return (get_string_from_table(vaddr2offset(*dynstr_offset), *dynstr_size, d_ptr));
    }

    throw std::runtime_error("string table not found!");
}


size_t ElfFile::get_dyn64_num() const {
    return num_dyn_entries;
}


size_t ElfFile::get_plt_rela64_num() const {
    if (jmprel_size) {
        if (*jmprel_size % sizeof(Elf64_Rela) != 0) {
            throw std::runtime_error("malformed file: jmprel table size not multiple of sizeof(Elf64_Rela)");
        }
        return *jmprel_size / sizeof(Elf64_Rela);
    }

    return 0;
}


size_t ElfFile::get_rela64_num() const {
    if (reloc_size) {
        if (*reloc_size % sizeof(Elf64_Rela) != 0) {
            throw std::runtime_error("malformed file: relocation table size not multiple of sizeof(Elf64_Rela)");
        }
        return *reloc_size / sizeof(Elf64_Rela);
    }

    return 0;
}


Elf64_Dyn ElfFile::get_dyn64(size_t dyn_idx) const {
    if (dyn_idx >= get_dyn64_num()) {
        throw std::runtime_error(std::format("dynamic entry index out of bounds: idx = {} entries = {}", dyn_idx, get_dyn64_num()));
    }

    if (dyn_sec_offset) {
        return read<Elf64_Dyn>(*dyn_sec_offset + (dyn_idx * sizeof(Elf64_Dyn)));
    }

    throw std::runtime_error("dynamic section not found!");
}


Elf64_Rela ElfFile::get_plt_rela64(size_t index) const {
    if (get_plt_rela64_num() == 0) {
        throw std::runtime_error("no relocation entries found!");
    }

    if (index >= get_plt_rela64_num()) {
        throw std::runtime_error(std::format("relocation index out of bounds: idx = {} entries = {}", index, get_plt_rela64_num()));
    }

    if (jmprel_offset) {
        return read<Elf64_Rela>(vaddr2offset(*jmprel_offset + (index * sizeof(Elf64_Rela))));
    }

    throw std::runtime_error("malformed file: no jmprel_offset");
}


Elf64_Rela ElfFile::get_rela64(size_t index) const {
    if (get_rela64_num() == 0) {
        throw std::runtime_error("no relocation entries found!");
    }

    if (index >= get_rela64_num()) {
        throw std::runtime_error(std::format("relocation index out of bounds ({} > {})!", index, get_rela64_num()));
    }

    if (reloc_offset) {
        return read<Elf64_Rela>(vaddr2offset(*reloc_offset + (index * sizeof(Elf64_Rela))));
    }

    throw std::runtime_error("malformed file: no reloc_offset");
}


ElfFile::rela_entry ElfFile::decode_rela64(Elf64_Rela rela, uintptr_t load_base) const {
    const uint64_t r_addend = rela.r_addend;
    const uint32_t r_sym = ELF64_R_SYM(rela.r_info);
    uint32_t r_type = ELF64_R_TYPE(rela.r_info);

    rela_entry info{};
    void* func = nullptr;

    switch(r_type) {
        case R_X86_64_RELATIVE:
        case R_X86_64_IRELATIVE: {
            info.value = load_base + r_addend;
            break;
        }

        case R_X86_64_64: {
            const Elf64_Sym sym = get_dyn_sym64(r_sym);
            info.sym_name = get_dyn_string(sym.st_name);
            if (sym.st_shndx != SHN_UNDEF) {
                info.value = load_base + sym.st_value + r_addend;
            } else {
                (void)dlerror();
                func = dlsym(RTLD_DEFAULT, std::string(info.sym_name).c_str());
                const char* err = dlerror();
                if (err != nullptr) {
                    info.resolved = (ELF64_ST_BIND(sym.st_info) == STB_WEAK);
                    info.error = err;
                }
                info.value = reinterpret_cast<uintptr_t>(func) + r_addend;
            }
            break;
        }

        case R_X86_64_GLOB_DAT: {
            const Elf64_Sym sym = get_dyn_sym64(r_sym);
            info.sym_name = get_dyn_string(sym.st_name);
            if (sym.st_shndx != SHN_UNDEF) {
                info.value = load_base + sym.st_value;
            } else {
                (void)dlerror();
                func = dlsym(RTLD_DEFAULT, std::string(info.sym_name).c_str());
                const char* err = dlerror();
                if (err != nullptr) {
                    info.resolved = (ELF64_ST_BIND(sym.st_info) == STB_WEAK);
                    info.error = err;
                }
                info.value = reinterpret_cast<uintptr_t>(func);
            }
            break;
        }

        case R_X86_64_COPY: {
            const Elf64_Sym sym = get_dyn_sym64(r_sym);
            info.sym_name = get_dyn_string(sym.st_name);
            (void)dlerror();
            func = dlsym(RTLD_DEFAULT, std::string(info.sym_name).c_str());
            const char* err = dlerror();
            if (err != nullptr) {
                info.resolved = (ELF64_ST_BIND(sym.st_info) == STB_WEAK);
                info.error = err;
            }
            info.value = reinterpret_cast<uintptr_t>(func);
            break;
        }

        case R_X86_64_JUMP_SLOT: {
            const Elf64_Sym sym = get_dyn_sym64(r_sym);
            info.sym_name = get_dyn_string(sym.st_name);
            if (sym.st_shndx != SHN_UNDEF) {
                info.value = load_base + sym.st_value;
            } else {
                (void)dlerror();
                func = dlsym(RTLD_DEFAULT, std::string(info.sym_name).c_str());
                const char* err = dlerror();
                if (err != nullptr) {
                    info.resolved = (ELF64_ST_BIND(sym.st_info) == STB_WEAK);
                    info.error = err;
                }
                info.value = reinterpret_cast<uintptr_t>(func);
            }
            break;
        }

        case R_X86_64_NONE: {
            break;
        }

        default:
            throw unsupported_rtype(std::format("error: r_type = {} not implemented", r_type));
    }

    Dl_info dl_info;
    if ((func != nullptr) && (dladdr(func, &dl_info) != 0U)) {
        info.lib_name = dl_info.dli_fname;
    }

    return info;
}


void ElfFile::resolve_deps(bool close_handles) {
    std::error_code ec;
    for (const auto& dep : needed_offset) {
        const std::string dep_name = std::string(get_dyn_string(dep));
        if (rpath) {
            for (const auto& search_path : *rpath) {
                const std::string full_dep_name = std::format("{}/{}", search_path, dep_name);
                if (std::filesystem::exists(full_dep_name, ec)) {
                    const void* handle = dlopen(full_dep_name.c_str(), RTLD_NOW | RTLD_GLOBAL);
                    if (handle != nullptr) {
                        goto loop_finish;
                    }
                }
            }
        }

        {
            const void* handle = dlopen(dep_name.c_str(), RTLD_NOW | RTLD_GLOBAL);
            if (handle == nullptr) {
                if (!close_handles) {
                    const char* err = dlerror();
                    if (err != nullptr) {
                        throw std::runtime_error(std::format("dlopen() failed: {} @ {}", std::string(err), __func__));
                    }
                }
            }
        }

        loop_finish:
    }
}


void ElfFile::exec [[noreturn]] (std::vector<char*> target_argv, exec_opts opts) {
    if (pt_load.empty()) {
        throw std::runtime_error("no PT_LOAD segments found!");
    }

    // argc
    if (target_argv.empty()) { throw std::runtime_error("argv missing"); }
    uint64_t argc = target_argv.size() - 1;

    // argv
    char** argv = target_argv.data();

    // host cleanup
    std::error_code ec;
    std::vector<int> fd_list;
    std::filesystem::directory_iterator dir_it{"/proc/self/fd", ec};
    for (; !ec && dir_it != std::filesystem::directory_iterator{}; dir_it.increment(ec)) {
        const int fd = std::stoi(dir_it->path().filename().string());
        const int flags = fcntl(fd, F_GETFD);

        if ((flags != -1) && ((flags & FD_CLOEXEC) != 0)) {
            fd_list.push_back(fd);
        }
    }

    for (auto fd_it : fd_list) {
        const int err = close(fd_it);
        if ((err == -1) && (errno != EBADF)) {
            std::println(stderr, "error: failed to close file descriptor, errno = {}", errno);
        }
    }

    for (int signum = 1; signum < _NSIG; signum++) {
        if ((signum != SIGKILL) && (signum != SIGSTOP)) {
            struct sigaction old_act{};
            sigaction(signum, nullptr, &old_act);

            if ((old_act.sa_handler != SIG_DFL) && (old_act.sa_handler != SIG_IGN)) {
                struct sigaction new_act{};
                new_act.sa_handler = SIG_DFL;
                sigaction(signum, &new_act, nullptr);
            }
        }
    }

    program_invocation_name = target_argv[0];
    char* slash = strrchr(target_argv[0], '/');
    program_invocation_short_name = (slash != nullptr) ? slash + 1 : target_argv[0];

    prctl(PR_SET_NAME, program_invocation_short_name);

    const Elf64_Ehdr ehdr = get_ehdr64();

    // page align all segments
    const size_t sgmt_base = align_down(sgmt_addr_min);
    const size_t sgmt_top = align_up(sgmt_addr_max);
    const size_t sgmt_size = sgmt_top - sgmt_base;
    ElfFile::memory_map sgmt_map = (ehdr.e_type == ET_DYN) ? ElfFile::memory_map(sgmt_size) : ElfFile::memory_map(sgmt_base, sgmt_size);
    const struct unwind {
        ElfFile::memory_map& mem;
        ~unwind() {
            mem.release_ptr();
            g_thrown = true;
        }
    } dont_unmap(sgmt_map);

    // copy PT_LOAD segments from file
    for (const auto& sgmt : pt_load) {
        if (!(sgmt.p_vaddr - sgmt_base > sgmt_map.get_size()) && (sgmt.p_filesz <= sgmt_map.get_size() - (sgmt.p_vaddr - sgmt_base))) {
            std::memcpy(static_cast<unsigned char*>(sgmt_map.get_ptr()) + sgmt.p_vaddr - sgmt_base, file_map.at(sgmt.p_offset, sgmt.p_filesz), sgmt.p_filesz);

            if (opts.patch_pattern && opts.patch_payload) {
                auto* start_look = static_cast<unsigned char*>(sgmt_map.get_ptr()) + sgmt.p_vaddr - sgmt_base;
                auto* end_look = static_cast<unsigned char*>(sgmt_map.get_ptr()) + sgmt.p_vaddr - sgmt_base + sgmt.p_filesz;
                auto* it = start_look;

                std::vector<unsigned char*> found{};

                while ((it = std::search(it, end_look, opts.patch_pattern->begin(), opts.patch_pattern->end())) != end_look) {
                    found.push_back(it);
                    it += opts.patch_pattern->size();
                }

                if (found.size() > 1) {
                    for (auto* match : found) {
                        output::msg(output::msg_type::EB_INFO, "vaddr: {:#018x} ... {:018x} : Pattern match found at offset {} *SKIPPED*", sgmt.p_vaddr, sgmt.p_vaddr + sgmt.p_memsz, match - start_look);
                    }
                } else if (found.size() == 1) {
                    std::memcpy(found.at(0), opts.patch_payload->data(), opts.patch_payload->size());
                    output::msg(output::msg_type::EB_INFO, "vaddr: {:#018x} ... {:#018x} : Pattern match found at offset {:#x} *ACTIVE*", sgmt.p_vaddr, sgmt.p_vaddr + sgmt.p_memsz, found.at(0) - start_look);
                } else {
                    output::msg(output::msg_type::EB_INFO, "vaddr: {:#018x} ... {:#018x} : Pattern match not found *SKIPPED*", sgmt.p_vaddr, sgmt.p_vaddr + sgmt.p_memsz);
                }
            }
        } else {
            throw std::runtime_error(std::format("malformed file: segment out of bounds p_vaddr = {} p_filesz = {} segment size = {}", sgmt.p_vaddr, sgmt.p_filesz, sgmt_map.get_size()));
        }
    }

    // DT_RELR
    if (!is_static && dt_relr.size && dt_relr.addr) {
        uint64_t relr_addr = 0;
        for (size_t relr_idx = 0; relr_idx < (*dt_relr.size / sizeof(Elf64_Relr)); relr_idx++) {
            uint64_t relr_word{};
            std::memcpy(&relr_word, sgmt_map.at(*dt_relr.addr + (relr_idx * sizeof(Elf64_Relr)) - sgmt_base, sizeof(Elf64_Relr)), sizeof(Elf64_Relr));

            if ((relr_word & 0x1) != 0U) {
                if (relr_addr == 0) {
                    throw std::runtime_error("malformed file: DT_RELR is really messed up!");
                }
                for (size_t bit_idx = 1; bit_idx < 64; bit_idx++) {
                    if (((relr_word >> bit_idx) & 0x1) != 0U) {
                        uint64_t entry_word{};
                        std::memcpy(&entry_word, sgmt_map.at(relr_addr - sgmt_base, sizeof(Elf64_Relr)), sizeof(Elf64_Relr));

                        entry_word += (reinterpret_cast<uintptr_t>(sgmt_map.get_ptr()) - sgmt_base);
                        std::memcpy(reinterpret_cast<unsigned char*>(sgmt_map.at(relr_addr - sgmt_base, sizeof(uint64_t))), &entry_word, sizeof(uint64_t));
                    }
                    relr_addr += sizeof(Elf64_Relr);
                }
            } else {
                uint64_t entry_word{};
                std::memcpy(&entry_word, sgmt_map.at(relr_word - sgmt_base, sizeof(Elf64_Relr)), sizeof(Elf64_Relr));
                entry_word += (reinterpret_cast<uintptr_t>(sgmt_map.get_ptr()) - sgmt_base);
                std::memcpy(reinterpret_cast<unsigned char*>(sgmt_map.at(relr_word - sgmt_base, sizeof(uint64_t))), &entry_word, sizeof(uint64_t));
                relr_addr = relr_word + sizeof(uint64_t);
            }
        }
    }

    resolve_deps(false);

    std::vector<ElfFile::sym_plus_addr> copy_symbols;

    // .rela.dyn
    for (size_t rel_idx = 0; rel_idx < get_rela64_num(); rel_idx++) {
        const Elf64_Rela rela = get_rela64(rel_idx);
        const size_t symtab_idx = ELF64_R_SYM(rela.r_info);

        if (!opts.blocklist.empty() && (symtab_idx != 0U)) {
            std::string symbol_name = std::string(get_dyn_string(get_dyn_sym64(symtab_idx).st_name));
            for (const auto& banned : opts.blocklist) {
                if (symbol_name == banned) {
                    throw std::runtime_error(std::format("blocked symbol {}() detected, aborting...", symbol_name));
                }
            }
        }

        ElfFile::rela_entry info = decode_rela64(rela, (ehdr.e_type == ET_EXEC) ? 0 : reinterpret_cast<uintptr_t>(sgmt_map.get_ptr()) - sgmt_base);
        if (info.resolved) {
            if (ELF64_R_TYPE(rela.r_info) == R_X86_64_COPY) {
                const size_t copy_bytes = get_dyn_sym64(symtab_idx).st_size;
                if (info.value != 0U) {
                    std::memcpy(reinterpret_cast<unsigned char*>(sgmt_map.at(rela.r_offset - sgmt_base, copy_bytes)), reinterpret_cast<const unsigned char*>(info.value), copy_bytes);
                    copy_symbols.push_back({
                            .symname = std::string(get_dyn_string(get_dyn_sym64(symtab_idx).st_name)),
                            .addr = reinterpret_cast<uintptr_t>(sgmt_map.at(rela.r_offset - sgmt_base, copy_bytes))
                        });
                }
            } else if (ELF64_R_TYPE(rela.r_info) != R_X86_64_NONE) {
                *reinterpret_cast<uint64_t*>(sgmt_map.at(rela.r_offset - sgmt_base, sizeof(uint64_t))) = info.value;
            }
        } else {
            output::msg(output::msg_type::EB_ERROR, "dlsym() failed: {}", info.error);
            if  (!opts.ignore_err) {
                throw std::runtime_error("load aborted due to unresolved symbols, try --ignore_errors");
            }
        }
    }

    // handle unresolved copy objects
    std::vector<phdr_info> data_vector;

    dl_iterate_phdr(load_lib_phdrs, &data_vector);

    if (!copy_symbols.empty()) {
        for(const auto& phdr : data_vector) {
            if (std::filesystem::exists(phdr.libname, ec)) {
                const ElfFile templib(phdr.libname.c_str());
                for (size_t rela_idx = 0; rela_idx < templib.get_rela64_num(); rela_idx++) {
                    const Elf64_Rela rela = templib.get_rela64(rela_idx);

                    for (const auto& rewrite_sym : copy_symbols) {
                        if ((ELF64_R_TYPE(rela.r_info) == R_X86_64_GLOB_DAT || ELF64_R_TYPE(rela.r_info) == R_X86_64_64) && rewrite_sym.symname == std::string(templib.get_dyn_string(templib.get_dyn_sym64(ELF64_R_SYM(rela.r_info)).st_name))) {
                            const uintptr_t page_start = align_down(phdr.addr + rela.r_offset);
                            const uintptr_t page_end = align_up(phdr.addr + rela.r_offset + 8);
                            const int ret = mprotect(reinterpret_cast<void*>(page_start), page_end - page_start, PROT_READ | PROT_WRITE);
                            if (ret == -1) {
                                throw std::runtime_error(std::format("mprotect() failed @ {}, errno = {}", __func__, errno));
                            }

                            *reinterpret_cast<uint64_t*>(phdr.addr + rela.r_offset) = (ELF64_R_TYPE(rela.r_info) == R_X86_64_GLOB_DAT) ? rewrite_sym.addr : rewrite_sym.addr + rela.r_addend;

                            for (size_t phdr_idx = 0; phdr_idx < templib.get_program_count(); phdr_idx++) {
                                const Elf64_Phdr libphdr = templib.get_phdr64(phdr_idx);

                                if (libphdr.p_type == PT_GNU_RELRO) {
                                    int prot = PROT_READ | PROT_WRITE;
                                    if ((libphdr.p_vaddr <= rela.r_offset) && (rela.r_offset < libphdr.p_vaddr + libphdr.p_memsz)) {
                                        prot = PROT_READ;
                                    }

                                    const int ret = mprotect(reinterpret_cast<void*>(page_start), page_end - page_start, prot);
                                    if (ret == -1) {
                                        throw std::runtime_error(std::format("mprotect() failed @ {}, errno = {}", __func__, errno));
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    bool install_exit_hook{true};

    if (opts.hook_target) {
        for (const auto& hook : *opts.hook_target) {
            if (hook == "exit") {
                install_exit_hook = false;
                break;
            }
        }
    }

    if (output::quiet) {
        install_exit_hook = false;
    }

    //  .rela.plt
    for (size_t rel_idx = 0; rel_idx < get_plt_rela64_num(); rel_idx++) {
        const Elf64_Rela rela = get_plt_rela64(rel_idx);
        const size_t symtab_idx = ELF64_R_SYM(rela.r_info);

        if (!opts.blocklist.empty() && (symtab_idx != 0U)) {
            std::string symbol_name = std::string(get_dyn_string(get_dyn_sym64(symtab_idx).st_name));
            for (const auto& banned : opts.blocklist) {
                if (symbol_name == banned) {
                    throw std::runtime_error(std::format("blocked symbol {}() detected, aborting...", symbol_name));
                }
            }
        }

        ElfFile::rela_entry info = decode_rela64(rela, (ehdr.e_type == ET_EXEC) ? 0 : reinterpret_cast<uintptr_t>(sgmt_map.get_ptr()) - sgmt_base );
        if (info.resolved) {
            // regular GOT entry
            if (ELF64_R_TYPE(rela.r_info) != R_X86_64_NONE) {
                *reinterpret_cast<uint64_t*>(sgmt_map.at(rela.r_offset - sgmt_base, sizeof(uint64_t))) = info.value;
            }

            if (install_exit_hook && (ELF64_R_TYPE(rela.r_info) == R_X86_64_JUMP_SLOT) && (info.sym_name == "exit")) {
                // install exit hook for return value capture
                g_exit_addr = info.value;
                *reinterpret_cast<uint64_t*>(sgmt_map.at(rela.r_offset - sgmt_base, sizeof(uint64_t))) = reinterpret_cast<uint64_t>(&hooker_exit);
                output::msg(output::msg_type::EB_INFO, "Exit hook: {} -> exit() : GOT rewrite {:#018x} -> {:#018x} *ACTIVE*", "hooker_exit()", info.value, reinterpret_cast<uintptr_t>(&hooker_exit));
            }

            if ((opts.hook_target && opts.hook_func) && ELF64_R_TYPE(rela.r_info) == R_X86_64_JUMP_SLOT) {
                // install user hooks (user hook on exit overwrites the default exit hook)
                for (auto&& [hook_target, hook_func] : std::views::zip(*opts.hook_target, *opts.hook_func)) {
                    if (info.sym_name == hook_target) {
                        void* handle = dlopen(hook_func.c_str(), RTLD_NOW);
                        if (handle == nullptr) {
                            const char* err = dlerror();
                            if (err != nullptr) {
                                throw std::runtime_error(std::format("dlopen() failed: {} @ {}", std::string(err), __func__));
                            }
                        }
                        (void)dlerror();
                        void* hook_init_addr = dlsym(handle, "elfboi_init_hook");
                        const char* err = dlerror();
                        if (err == nullptr) {
                            const void* hook_addr = reinterpret_cast<void*(*)(void*)>(hook_init_addr)(reinterpret_cast<void*>(info.value));
                            output::msg(output::msg_type::EB_INFO, "Custom hook: {} -> {}() : GOT rewrite {:#018x} -> {:#018x} *ACTIVE*", hook_func, info.sym_name, info.value, reinterpret_cast<uintptr_t>(hook_addr));

                            *reinterpret_cast<uint64_t*>(sgmt_map.at(rela.r_offset - sgmt_base, sizeof(uint64_t))) = reinterpret_cast<uint64_t>(hook_addr);
                        } else {
                            throw std::runtime_error(std::format("dlsym() failed: {} @ {}", std::string(err), __func__));
                        }
                    }
                }
            }
        } else {
            output::msg(output::msg_type::EB_ERROR, "dlsym() failed: {}", info.error);
            if (!opts.ignore_err) {
                throw std::runtime_error("load aborted due to unresolved symbols, try --ignore_errors");
            }
        }
    }

    // set segment permissions (set R+X for ifunc resolvers)
    for (const auto& sgmt : pt_load) {
        if ((sgmt.p_flags & PF_X) != 0U) {
            int prot = PROT_EXEC;
            if ((sgmt.p_flags & PF_R) != 0U) { prot |= PROT_READ; }
            if ((sgmt.p_flags & PF_W) != 0U) { prot |= PROT_WRITE; }

            const size_t lo_align = align_down(reinterpret_cast<uintptr_t>(sgmt_map.get_ptr()) + sgmt.p_vaddr - sgmt_base);
            const size_t hi_align = align_up(reinterpret_cast<uintptr_t>(sgmt_map.get_ptr()) + sgmt.p_vaddr - sgmt_base + sgmt.p_memsz);

            const int ret = mprotect(reinterpret_cast<void*>(lo_align), hi_align - lo_align, prot);
            if (ret == -1) {
                throw std::runtime_error(std::format("mprotect() failed @ {}, errno = {}", __func__, errno));
            }
        }
    }

    // process indirect functions for .rela.dyn
    for (size_t rel_idx = 0; rel_idx < get_rela64_num(); rel_idx++) {
        const Elf64_Rela rela = get_rela64(rel_idx);
        const ElfFile::rela_entry info = decode_rela64(rela, (ehdr.e_type == ET_EXEC) ? 0 : reinterpret_cast<uintptr_t>(sgmt_map.get_ptr()) - sgmt_base);
        if (!(info.resolved || opts.ignore_err)) {
            throw std::runtime_error(std::format("{} @ .rela.dyn", info.error));
        }
        if (ELF64_R_TYPE(rela.r_info) == R_X86_64_IRELATIVE) {
            const uint64_t resolved = reinterpret_cast<uint64_t(*)()>(info.value)();
            *reinterpret_cast<uint64_t*>(sgmt_map.at(rela.r_offset - sgmt_base, sizeof(uint64_t))) = resolved;
        }
    }

    // process indirect functions for .rela.plt
    for (size_t rel_idx = 0; rel_idx < get_plt_rela64_num(); rel_idx++) {
        const Elf64_Rela rela = get_plt_rela64(rel_idx);
        const ElfFile::rela_entry info = decode_rela64(rela, (ehdr.e_type == ET_EXEC) ? 0 : reinterpret_cast<uintptr_t>(sgmt_map.get_ptr()) - sgmt_base);
        if (!(info.resolved || opts.ignore_err)) {
            throw std::runtime_error(std::format("{} @ .rela.plt", info.error));
        }
        if (ELF64_R_TYPE(rela.r_info) == R_X86_64_IRELATIVE) {
            const uint64_t resolved = reinterpret_cast<uint64_t(*)()>(info.value)();
            *reinterpret_cast<uint64_t*>(sgmt_map.at(rela.r_offset - sgmt_base, sizeof(uint64_t))) = resolved;
        }
    }

    // set segment permissions
    for (const auto& sgmt : pt_load) {
        const size_t lo_align = align_down(reinterpret_cast<uintptr_t>(sgmt_map.get_ptr()) + sgmt.p_vaddr - sgmt_base);
        const size_t hi_align = align_up(reinterpret_cast<uintptr_t>(sgmt_map.get_ptr()) + sgmt.p_vaddr - sgmt_base + sgmt.p_memsz);

        int prot = 0;
        if ((sgmt.p_flags & PF_R) != 0U) { prot |= PROT_READ; }
        if ((sgmt.p_flags & PF_W) != 0U) { prot |= PROT_WRITE; }
        if ((sgmt.p_flags & PF_X) != 0U) { prot |= PROT_EXEC; }

        const int ret = mprotect(reinterpret_cast<void*>(lo_align), hi_align - lo_align, prot);
        if (ret == -1) {
            throw std::runtime_error(std::format("mprotect() failed @ {}, errno = {}", __func__, errno));
        }
    }

    // set relro permissions
    if (!is_static && relro) {
        const size_t relro_lo = align_down(reinterpret_cast<uintptr_t>(sgmt_map.get_ptr()) + relro->p_vaddr - sgmt_base);
        const size_t relro_hi = align_down(reinterpret_cast<uintptr_t>(sgmt_map.get_ptr()) + relro->p_vaddr - sgmt_base + relro->p_memsz);

        const int ret = mprotect(reinterpret_cast<void*>(relro_lo), relro_hi - relro_lo, PROT_READ);
        if (ret == -1) {
            throw std::runtime_error(std::format("mprotect() failed @ {}, errno = {}", __func__, errno));
        }
    }

    // prepare stack
    rlimit limits{};
    if (getrlimit(RLIMIT_STACK, &limits) == -1) {
        throw std::runtime_error(std::format("getrlimit() failed @ {}, errno = {}", __func__, errno));
    }
    const size_t stack_size = (limits.rlim_cur == RLIM_INFINITY) ? 8UL * 1024 * 1024 : limits.rlim_cur;

    const ElfFile::memory_map stack_map(stack_size + getpagesize());

    // envp
    size_t num_envp_items = 0;
    while(environ[num_envp_items] != nullptr) {
        num_envp_items++;
    }

    // auxv
    std::vector<Elf64_auxv_t> auxv{};
    Elf64_auxv_t tmp;

    tmp.a_type = AT_PHDR;
    if (pt_phdr.addr && pt_phdr.size) {
        sgmt_map.at(*pt_phdr.addr - sgmt_base, ph_num * ph_entsize);
        tmp.a_un.a_val = reinterpret_cast<uintptr_t>(sgmt_map.get_ptr()) + *pt_phdr.addr - sgmt_base;
    } else {
        const Elf64_Phdr phdr = get_load_segment(sgmt_base);
        if ((phdr.p_offset == 0) && ((ph_off <= phdr.p_filesz) && (ph_num * ph_entsize <= phdr.p_filesz - ph_off))) {
            sgmt_map.at(ph_off, ph_num * ph_entsize);
            tmp.a_un.a_val = reinterpret_cast<uintptr_t>(sgmt_map.get_ptr()) + ph_off;
        } else {
            throw std::runtime_error("file is malformed way beyond recognition! to be honest you're probably better off deleting it.");
        }
    }
    auxv.push_back(tmp);

    tmp.a_type = AT_PHENT;
    tmp.a_un.a_val = ph_entsize;
    auxv.push_back(tmp);

    tmp.a_type = AT_PHNUM;
    tmp.a_un.a_val = ph_num;
    auxv.push_back(tmp);

    tmp.a_type = AT_PAGESZ;
    tmp.a_un.a_val = getpagesize();
    auxv.push_back(tmp);

    tmp.a_type = AT_SECURE;
    tmp.a_un.a_val = 0;
    auxv.push_back(tmp);

    tmp.a_type = AT_ENTRY;
    tmp.a_un.a_val = reinterpret_cast<uintptr_t>(sgmt_map.get_ptr()) + entry - sgmt_base;
    auxv.push_back(tmp);

    tmp.a_type = AT_BASE;
    tmp.a_un.a_val = 0;
    auxv.push_back(tmp);

    tmp.a_type = AT_EXECFN;
    const size_t execfn_idx = auxv.size();
    auxv.push_back(tmp);

    const std::array passthru_vars = { AT_CLKTCK, AT_UID, AT_EUID, AT_GID, AT_EGID, AT_SYSINFO_EHDR, AT_HWCAP, AT_HWCAP2, AT_MINSIGSTKSZ, AT_RSEQ_FEATURE_SIZE, AT_RSEQ_ALIGN };

    for (auto val : passthru_vars) {
        tmp.a_type = val;
        tmp.a_un.a_val = getauxval(val);
        auxv.push_back(tmp);
    }

    constexpr ssize_t rnd_bytes = 16;
    const ssize_t rnd = getrandom(static_cast<unsigned char*>(stack_map.get_ptr()) + stack_map.get_size() - rnd_bytes, rnd_bytes, 0);   // store random bytes at the top of the stack
    if (rnd != rnd_bytes) {
        throw std::runtime_error(std::format("getrandom() failed @ {}, errno = {}", __func__, errno));
    }
    tmp.a_type = AT_RANDOM;
    tmp.a_un.a_val = reinterpret_cast<uintptr_t>(stack_map.get_ptr()) + stack_map.get_size() - rnd_bytes;
    auxv.push_back(tmp);

    tmp.a_type = AT_NULL;
    tmp.a_un.a_val = 0;
    auxv.push_back(tmp);

    size_t argv_strings_size = 0;
    for (size_t arg_idx = 0; arg_idx < argc; arg_idx++) {
        argv_strings_size += std::string_view(argv[arg_idx]).size() + 1;
    }

    size_t envp_strings_size = 0;
    for (size_t env_idx = 0; env_idx < num_envp_items; env_idx++) {
        envp_strings_size += std::string_view(environ[env_idx]).size() + 1;
    }

    const size_t stack_data_size = sizeof(argc) + (target_argv.size() * sizeof(char*)) +( (num_envp_items + 1) * sizeof(char*)) + (auxv.size() * sizeof(Elf64_auxv_t)) + argv_strings_size + envp_strings_size + 16;
    uintptr_t stack_data_begin = reinterpret_cast<uintptr_t>(stack_map.get_ptr()) + stack_map.get_size() - stack_data_size;
    stack_data_begin = ((stack_data_begin >> 4) << 4);  // 16-byte alignment for argc

    std::memcpy(reinterpret_cast<char*>(stack_data_begin), &argc, sizeof(argc));

    size_t auxv_offset = 0;
    for (const auto& auxval : auxv) {
        std::memcpy(reinterpret_cast<char*>(stack_data_begin + sizeof(argc) + (target_argv.size() * sizeof(char*)) + ((num_envp_items + 1) * sizeof(char*)) + auxv_offset), &auxval, sizeof(auxval));
        auxv_offset += sizeof(auxval);
    }

    size_t argv_offset = 0;
    const size_t argv_begin = stack_data_begin + sizeof(argc) + (target_argv.size() * sizeof(char*)) + ((num_envp_items + 1) * sizeof(char*));
    for (size_t arg_idx = 0; arg_idx < argc; arg_idx++) {
        const uintptr_t argv_ptr_addr = stack_data_begin + sizeof(argc) + (arg_idx * sizeof(char*));
        const uintptr_t argv_str_addr = argv_begin + (auxv.size() * sizeof(Elf64_auxv_t)) + argv_offset;
        std::memcpy(reinterpret_cast<char*>(argv_str_addr), argv[arg_idx], std::string_view(argv[arg_idx]).size() * sizeof(char));
        *reinterpret_cast<uintptr_t*>(argv_ptr_addr) = argv_str_addr;
        // account for null terminator (not explicitly written since allocation is zero-initialized
        argv_offset += std::string_view(argv[arg_idx]).size() + 1;
    }
    *reinterpret_cast<uintptr_t*>(argv_begin + (execfn_idx * sizeof(Elf64_auxv_t)) + 8) = argv_begin + (auxv.size() * sizeof(Elf64_auxv_t));

    size_t envp_offset = 0;
    for (size_t env_idx = 0; env_idx < num_envp_items; env_idx++) {
        const uintptr_t envp_ptr_addr = stack_data_begin + sizeof(argc) + (target_argv.size() * sizeof(char*)) + (env_idx * sizeof(char*));
        const uintptr_t envp_str_addr = stack_data_begin + sizeof(argc) + (target_argv.size() * sizeof(char*)) + ((num_envp_items + 1) * sizeof(char*)) + (auxv.size() * sizeof(Elf64_auxv_t)) + argv_strings_size + envp_offset;
        std::memcpy(reinterpret_cast<char*>(envp_str_addr), environ[env_idx], std::string_view(environ[env_idx]).size() * sizeof(char));
        *reinterpret_cast<uintptr_t*>(envp_ptr_addr) = envp_str_addr;
        envp_offset += std::string_view(environ[env_idx]).size() + 1;
    }

    // set stack permissions
    if (gnu_stack) {
        const int stack_prot = (PROT_READ | PROT_WRITE) | (((gnu_stack->p_flags & PF_X) != 0U) ? PROT_EXEC : 0);
        const int ret = mprotect(reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(stack_map.get_ptr()) + getpagesize()), stack_map.get_size() - getpagesize(), stack_prot);
        if (ret == -1) {
            throw std::runtime_error(std::format("mprotect() failed @ {}, errno = {}", __func__, errno));
        }
    }

    // stack guard page
    const int ret = mprotect(stack_map.get_ptr(), getpagesize(), PROT_NONE);
    if (ret == -1) {
        throw std::runtime_error(std::format("mprotect() failed @ {}, errno = {}", __func__, errno));
    }

    if (!is_static) {
        int32_t eh_frame_hdr{};
        for (size_t p_idx = 0; p_idx < get_program_count(); p_idx++) {
            const Elf64_Phdr phdr = get_phdr64(p_idx);
            if (phdr.p_type == PT_GNU_EH_FRAME) {
                uint8_t eh_frame_ptr_enc{};
                std::memcpy(&eh_frame_ptr_enc, sgmt_map.at(phdr.p_vaddr + sizeof(uint8_t) - sgmt_base, sizeof(uint8_t)), sizeof(uint8_t));
                if (eh_frame_ptr_enc != 0x1b) {
                    output::msg(output::msg_type::EB_WARN, "couldn't register unwind tables, C++ exceptions not working!");
                    break;
                }
                std::memcpy(&eh_frame_hdr, sgmt_map.at(phdr.p_vaddr + (4 * sizeof(uint8_t)) - sgmt_base, sizeof(int32_t)), sizeof(int32_t));

                void* libgcc = dlsym(RTLD_DEFAULT, "__register_frame");
                if (libgcc == nullptr) {
                    output::msg(output::msg_type::EB_WARN, "couldn't register unwind tables, C++ exceptions not working!");
                    break;
                }

                Dl_info dl_info;
                void* addr_libgcc{};
                if ((dladdr(libgcc, &dl_info)) != 0) {
                    addr_libgcc = dl_info.dli_fbase;
                }

                void* addr_libunwind{};
                void* libunwind = dlsym(RTLD_DEFAULT, "__unw_add_dynamic_fde");
                if ((libunwind != nullptr) && (dladdr(libunwind, &dl_info) != 0)) {
                    addr_libunwind = dl_info.dli_fbase;
                }

                if ((libunwind != nullptr) && (addr_libgcc == addr_libunwind)) {
                    std::array<uint8_t, 2> fde_enc{};
                    std::memcpy(&fde_enc, sgmt_map.at(phdr.p_vaddr + (2 * sizeof(uint8_t)) - sgmt_base, sizeof(fde_enc)), sizeof(fde_enc));
                    if (fde_enc == std::array<uint8_t, 2>{0x03, 0x3b}) {
                        uint32_t fde_count{};
                        std::memcpy(&fde_count, sgmt_map.at(phdr.p_vaddr + 8 - sgmt_base, sizeof(uint32_t)), sizeof(uint32_t));
                        for (uint32_t f_idx = 0; f_idx < fde_count; f_idx++) {
                            int32_t fde_addr{};
                            std::memcpy(&fde_addr, sgmt_map.at(phdr.p_vaddr + (4 * sizeof(uint8_t)) + (2 * sizeof(uint32_t)) + (8 * static_cast<size_t>(f_idx)) + 4 - sgmt_base, sizeof(int32_t)), sizeof(int32_t));
                            reinterpret_cast<void(*)(uintptr_t)>(libunwind)(reinterpret_cast<uintptr_t>(sgmt_map.at(phdr.p_vaddr + fde_addr - sgmt_base, sizeof(uintptr_t))));
                        }
                    } else {
                        output::msg(output::msg_type::EB_WARN, "couldn't register unwind tables, C++ exceptions not working!");
                        break;
                    }

                } else {
                    reinterpret_cast<void(*)(void*)>(libgcc)(sgmt_map.at(phdr.p_vaddr + 4 + eh_frame_hdr - sgmt_base, sizeof(int32_t)));
                }

                break;
            }
        }

        if (dt_fini_array.addr && dt_fini_array.size) {
            const char* fini_array = reinterpret_cast<char*>(sgmt_map.at(*dt_fini_array.addr - sgmt_base, *dt_fini_array.size));
            for (size_t init_func_idx = 1; init_func_idx <= (*dt_fini_array.size >> 3); init_func_idx++) {
                uintptr_t fini_addr = 0;
                std::memcpy(&fini_addr, fini_array + *dt_fini_array.size - (init_func_idx * sizeof(uintptr_t)), sizeof(uintptr_t));
                fini_funcs.push_back(fini_addr);
            };
        }

        if (dt_fini.addr) {
            fini_funcs.push_back(reinterpret_cast<uintptr_t>(sgmt_map.at(*dt_fini.addr - sgmt_base, 1)));
        }

        std::atexit(&run_fini_funcs);

        if (dt_preinit.addr && dt_preinit.size) {
            const char* init_funcs = reinterpret_cast<char*>(sgmt_map.at(*dt_preinit.addr - sgmt_base, *dt_preinit.size));
            for (size_t init_func_idx = 0; init_func_idx < (*dt_preinit.size >> 3); init_func_idx++) {
                uintptr_t init_addr = 0;
                std::memcpy(&init_addr, init_funcs + (init_func_idx * sizeof(uintptr_t)), sizeof(uintptr_t));
                reinterpret_cast<void(*)(int, char**, char**)>(init_addr)(static_cast<int>(argc), argv, environ);
            }
        }

        if (dt_init.addr) {
            reinterpret_cast<void(*)(int, char**, char**)>(reinterpret_cast<uintptr_t>(sgmt_map.at(*dt_init.addr - sgmt_base, 1)))(static_cast<int>(argc), argv, environ);
        }

        if (dt_init_array.addr && dt_init_array.size) {
            const char* init_funcs = reinterpret_cast<char*>(sgmt_map.at(*dt_init_array.addr - sgmt_base, *dt_init_array.size));
            for (size_t init_func_idx = 0; init_func_idx < (*dt_init_array.size >> 3); init_func_idx++) {
                uintptr_t init_addr = 0;
                std::memcpy(&init_addr, init_funcs + (init_func_idx * sizeof(uintptr_t)), sizeof(uintptr_t));
                reinterpret_cast<void(*)(int, char**, char**)>(init_addr)(static_cast<int>(argc), argv, environ);
            }
        }
    }

    // update guest stack end for dynamic binaries
    if (!is_static) {
        void* stack_end = dlsym(RTLD_DEFAULT, "__libc_stack_end");
        if (stack_end == nullptr) {
            throw std::runtime_error(std::format("dlsym() failed"));
        }

        int ret = mprotect(reinterpret_cast<void*>(align_down(reinterpret_cast<uintptr_t>(stack_end))), getpagesize(), PROT_READ | PROT_WRITE);
        if (ret != 0) {
            throw std::runtime_error(std::format("mprotect() failed, errno = {}", errno));
        }
        std::memcpy(stack_end, &stack_data_begin, sizeof(uintptr_t));
        ret = mprotect(reinterpret_cast<void*>(align_down(reinterpret_cast<uintptr_t>(stack_end))), getpagesize(), PROT_READ);
        if (ret != 0) {
            throw std::runtime_error(std::format("mprotect() failed, errno = {}", errno));
        }
    }

    register const uintptr_t r_entry asm("r14") = reinterpret_cast<uintptr_t>(sgmt_map.get_ptr()) + entry - sgmt_base;
    register const uintptr_t r_sp asm("r15") = stack_data_begin;

    output::msg(output::msg_type::EB_SYS, "--> Jumping...");

    __asm__ volatile (
        "movq %%r15, %%rsp\n\t"
        "xor %%rbp, %%rbp\n\t"
        "xor %%rdx, %%rdx\n\t"
        "jmp *%%r14\n\t"
        :
        : "r"(r_entry), "r"(r_sp)
        : "memory"
    );

    std::unreachable();
}
