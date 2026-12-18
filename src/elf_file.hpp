// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Ensio Bitti
#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <print>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <elf.h>
#include <unistd.h>


struct exec_opts {
    std::optional<std::vector<std::string>> hook_target;
    std::optional<std::vector<std::string>> hook_func;
    std::optional<std::vector<unsigned char>> patch_pattern;
    std::optional<std::vector<unsigned char>> patch_payload;
    std::vector<std::string> blocklist;
    bool ignore_err{false};
};

struct addr_plus_sz { std::optional<uintptr_t> addr; std::optional<size_t> size; };

struct unsupported_rtype : std::runtime_error { using std::runtime_error::runtime_error; };

class ElfFile {
    private:
        size_t sect_strtab_offset{};  // section name string table offset
        size_t sect_strtab_size{};    // section name string table size
        size_t ph_off{};              // program header offset
        size_t ph_num{};              // number of program header entries
        size_t ph_entsize{};          // program header entry size
        size_t sh_off{};              // section header offset
        size_t sh_num{};              // number of section header entries
        size_t sh_entsize{};          // section header entry size
        size_t entry{};               // entry point address

        size_t sgmt_addr_min{};
        size_t sgmt_addr_max{};

        std::string_view get_string_from_table(size_t strtab_offset, size_t strtab_size, size_t sh_name) const;
        void parse_elf_header();
        void parse_section_headers();
        void parse_program_headers();
        void parse_dynamic_entries();
        std::vector<std::string> parse_path_list(std::string_view tmp_str) const;

        std::vector<Elf64_Phdr> pt_load;
        std::vector<Elf64_Phdr> pt_dynamic;
        std::vector<size_t> needed_offset;
        std::optional<Elf64_Phdr> relro;
        std::optional<Elf64_Phdr> gnu_stack;
        bool is_static{true};

        // DYNSYM parameters
        std::optional<size_t> dynsym_offset;
        std::optional<size_t> dynsym_size;
        std::optional<size_t> dynsym_entsize;
        // SYMTAB parameters
        std::optional<size_t> symtab_offset;
        std::optional<size_t> symtab_size;
        std::optional<size_t> symtab_entsize;
        std::optional<size_t> symtab_strtab_offset;
        std::optional<size_t> symtab_strtab_size;

        size_t num_dyn_entries{};
        std::optional<size_t> dyn_sec_offset;
        std::optional<size_t> dyn_sec_size;
        std::optional<size_t> dynstr_offset;
        std::optional<size_t> dynstr_size;
        std::optional<size_t> reloc_offset;
        std::optional<size_t> reloc_size;
        std::optional<size_t> jmprel_offset;
        std::optional<size_t> jmprel_size;

        std::optional<std::vector<std::string>> rpath;

        addr_plus_sz pt_phdr;
        addr_plus_sz dt_init;
        addr_plus_sz dt_init_array;
        addr_plus_sz dt_preinit;
        addr_plus_sz dt_fini;
        addr_plus_sz dt_fini_array;
        addr_plus_sz dt_relr;
        inline static std::vector<uintptr_t> fini_funcs;

        template<class T> T read(size_t offset) const;

        class memory_map {
            private:
                void* ptr;
                size_t size;
                std::optional<std::string> file_name;

            public:
                memory_map(const char* fname, int prot, int flags);
                memory_map(size_t map_size);
                memory_map(size_t map_addr, size_t map_size);
                ~memory_map();
                void* get_ptr() const;
                void release_ptr();
                size_t get_size() const;
                const std::string& get_fname() const;
                memory_map(const memory_map&) = delete;
                memory_map(memory_map&& other) noexcept;
                memory_map& operator=(const memory_map&) = delete;
                memory_map& operator=(memory_map&& other) noexcept;

                void* at(size_t offset, size_t len) const;
        };

        memory_map file_map;

        Elf64_Phdr get_load_segment(size_t vaddr) const;
        uintptr_t vaddr2offset(uintptr_t vaddr) const;

        static void run_fini_funcs();


    public:
        ElfFile(const char* fname);
        ~ElfFile() = default;
        ElfFile(const ElfFile&) = delete;
        ElfFile(ElfFile&& other) = delete;
        ElfFile& operator=(const ElfFile&) = delete;
        ElfFile& operator=(ElfFile&& other) = delete;

        struct rela_entry { std::string sym_name; std::string lib_name; uint64_t value{}; bool resolved{true}; std::string error; };
        struct phdr_info { Elf64_Addr addr; const Elf64_Phdr* phdr; size_t phnum; std::string libname; };
        struct sym_plus_addr { std::string symname; uintptr_t addr; };


        Elf64_Ehdr get_ehdr64() const;
        Elf64_Shdr get_shdr64(size_t index) const;
        Elf64_Phdr get_phdr64(size_t index) const;
        Elf64_Sym get_sym64(size_t sym_idx) const;
        Elf64_Sym get_dyn_sym64(size_t sym_idx) const;
        Elf64_Dyn get_dyn64(size_t dyn_idx) const;
        Elf64_Rela get_rela64(size_t index) const;
        Elf64_Rela get_plt_rela64(size_t index) const;

        rela_entry decode_rela64(Elf64_Rela rela, uintptr_t load_base) const;


        size_t get_program_count() const;
        size_t get_section_count() const;
        size_t get_sym64_num() const;
        size_t get_dyn_sym64_num() const;
        size_t get_dyn64_num() const;
        size_t get_rela64_num() const;
        size_t get_plt_rela64_num() const;

        std::string_view get_section_name(size_t sh_name) const;
        std::string_view get_symbol_name(size_t st_name) const;
        std::string_view get_dyn_string(size_t d_ptr) const;

        void resolve_deps(bool close_handles = true);
        void exec [[noreturn]] (std::vector<char*> target_argv, exec_opts opts);
};
