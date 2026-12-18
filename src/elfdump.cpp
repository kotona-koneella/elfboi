// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Ensio Bitti
#include <print>
#include <stdexcept>

#include <elf.h>

#include "elf_file.hpp"

std::string_view etype_string(size_t e_type) {
    switch(e_type) {
        case ET_NONE:
            return "ET_NONE";
        case ET_REL:
            return "ET_REL";
        case ET_EXEC:
            return "ET_EXEC";
        case ET_DYN:
            return "ET_DYN";
        case ET_CORE:
            return "ET_CORE";
        case ET_LOOS:
            return "ET_LOOS";
        case ET_HIOS:
            return "ET_HIOS";
        case ET_LOPROC:
            return "ET_LOPROC";
        case ET_HIPROC:
            return "ET_HIPROC";
        default:
            return "<ERROR>";
    }
}

std::string_view emachine_string(size_t e_machine) {
    switch(e_machine) {
        case EM_386:
            return "EM_386";
        case EM_X86_64:
            return "EM_X86_64";
        default:
            return "<ERROR>";
    }
}

std::string_view ptype_string(size_t p_type) {
    switch (p_type) {
        case PT_NULL:
            return "PT_NULL";
        case PT_LOAD:
            return "PT_LOAD";
        case PT_DYNAMIC:
            return "PT_DYNAMIC";
        case PT_INTERP:
            return "PT_INTERP";
        case PT_NOTE:
            return "PT_NOTE";
        case PT_SHLIB:
            return "PT_SHLIB";
        case PT_PHDR:
            return "PT_PHDR";
        case PT_TLS:
            return "PT_TLS";
        case PT_LOOS:
            return "PT_LOOS";
        case PT_GNU_EH_FRAME:
            return "PT_GNU_EH_FRAME";
        case PT_GNU_STACK:
            return "PT_GNU_STACK";
        case PT_GNU_RELRO:
            return "PT_GNU_RELRO";
        case PT_GNU_PROPERTY:
            return "PT_GNU_PROPERTY";
        case PT_HIOS:
            return "PT_HIOS";
        case PT_LOPROC:
            return "PT_LOPROC";
        case PT_HIPROC:
            return "PT_HIPROC";
        default:
            return "<ERROR>";
    }
}

std::string_view shtype_string(size_t sh_type) {
    switch (sh_type) {
        case SHT_NULL:
            return "SHT_NULL";
        case SHT_PROGBITS:
            return "SHT_PROGBITS";
        case SHT_SYMTAB:
            return "SHT_SYMTAB";
        case SHT_STRTAB:
            return "SHT_STRTAB";
        case SHT_RELA:
            return "SHT_RELA";
        case SHT_HASH:
            return "SHT_HASH";
        case SHT_DYNAMIC:
            return "SHT_DYNAMIC";
        case SHT_NOTE:
            return "SHT_NOTE";
        case SHT_NOBITS:
            return "SHT_NOBITS";
        case SHT_REL:
            return "SHT_REL";
        case SHT_DYNSYM:
            return "SHT_DYNSYM";
        case SHT_INIT_ARRAY:
            return "SHT_INIT_ARRAY";
        case SHT_FINI_ARRAY:
            return "SHT_FINI_ARRAY";
        case SHT_GNU_HASH:
            return "SHT_GNU_HASH";
        case SHT_GNU_verneed:
            return "SHT_GNU_verneed";
        case SHT_GNU_versym:
            return "SHT_GNU_versym";
        default:
            return "<ERROR>";
    }
}

int main(int argc, char** argv) {
    try {
        if (argc != 2) {
            std::println("elfdump: dump machine readable ELF structs, to run: elfdump <input>");
            return 1;
        }

        ElfFile elf(argv[1]);

        Elf64_Ehdr ehdr = elf.get_ehdr64();
        std::println("ehdr.e_type\t{:#x}", ehdr.e_type);
        std::println("ehdr.e_machine\t{:#x}", ehdr.e_machine);
        std::println("ehdr.e_version\t{:#x}", ehdr.e_version);
        std::println("ehdr.e_entry\t{:#x}", ehdr.e_entry);
        std::println("ehdr.e_phoff\t{:#x}", ehdr.e_phoff);
        std::println("ehdr.e_shoff\t{:#x}", ehdr.e_shoff);
        std::println("ehdr.e_flags\t{:#x}", ehdr.e_flags);
        std::println("ehdr.e_ehsize\t{:#x}", ehdr.e_ehsize);
        std::println("ehdr.e_phentsize\t{:#x}", ehdr.e_phentsize);
        std::println("ehdr.e_phnum\t{:#x}", ehdr.e_phnum);
        std::println("ehdr.e_shentsize\t{:#x}", ehdr.e_shentsize);
        std::println("ehdr.e_shnum\t{:#x}", ehdr.e_shnum);
        std::println("ehdr.e_shstrndx\t{:#x}", ehdr.e_shstrndx);

        for (size_t idx = 0; idx < elf.get_program_count(); idx++) {
            Elf64_Phdr phdr = elf.get_phdr64(idx);
            std::println("phdr[{}].p_type\t{:#x}", idx, phdr.p_type);
            std::println("phdr[{}].p_flags\t{:#x}", idx, phdr.p_flags);
            std::println("phdr[{}].p_offset\t{:#x}", idx, phdr.p_offset);
            std::println("phdr[{}].p_vaddr\t{:#x}", idx, phdr.p_vaddr);
            std::println("phdr[{}].p_paddr\t{:#x}", idx, phdr.p_paddr);
            std::println("phdr[{}].p_filesz\t{:#x}", idx, phdr.p_filesz);
            std::println("phdr[{}].p_memsz\t{:#x}", idx, phdr.p_memsz);
            std::println("phdr[{}].p_align\t{:#x}", idx, phdr.p_align);
        }

        for (size_t idx = 0; idx < elf.get_section_count(); idx++) {
            Elf64_Shdr shdr = elf.get_shdr64(idx);
            std::println("shdr[{}].sh_name\t{}", idx, elf.get_section_name(shdr.sh_name));
            std::println("shdr[{}].sh_type\t{:#x}", idx, shdr.sh_type);
            std::println("shdr[{}].sh_flags\t{:#x}", idx, shdr.sh_flags);
            std::println("shdr[{}].sh_addr\t{:#x}", idx, shdr.sh_addr);
            std::println("shdr[{}].sh_offset\t{:#x}", idx, shdr.sh_offset);
            std::println("shdr[{}].sh_size\t{:#x}", idx, shdr.sh_size);
            std::println("shdr[{}].sh_link\t{:#x}", idx, shdr.sh_link);
            std::println("shdr[{}].sh_info\t{:#x}", idx, shdr.sh_info);
            std::println("shdr[{}].sh_addralign\t{:#x}", idx, shdr.sh_addralign);
            std::println("shdr[{}].sh_entsize\t{:#x}", idx, shdr.sh_entsize);
        }

        for (size_t idx = 0; idx < elf.get_dyn_sym64_num(); idx++) {
            Elf64_Sym dynsym = elf.get_dyn_sym64(idx);
            std::println("dynsym[{}].st_name\t{}", idx, elf.get_dyn_string(dynsym.st_name));
            std::println("dynsym[{}].st_info\t{:#x}", idx, dynsym.st_info);
            std::println("dynsym[{}].st_other\t{:#x}", idx, dynsym.st_other);
            std::println("dynsym[{}].st_shndx\t{:#x}", idx, dynsym.st_shndx);
            std::println("dynsym[{}].st_value\t{:#x}", idx, dynsym.st_value);
            std::println("dynsym[{}].st_size\t{:#x}", idx, dynsym.st_size);
        }

        for (size_t idx = 0; idx < elf.get_sym64_num(); idx++) {
            Elf64_Sym symtab = elf.get_sym64(idx);
            std::println("symtab[{}].st_name\t{}", idx, elf.get_symbol_name(symtab.st_name));
            std::println("symtab[{}].st_info\t{:#x}", idx, symtab.st_info);
            std::println("symtab[{}].st_other\t{:#x}", idx, symtab.st_other);
            std::println("symtab[{}].st_shndx\t{:#x}", idx, symtab.st_shndx);
            std::println("symtab[{}].st_value\t{:#x}", idx, symtab.st_value);
            std::println("symtab[{}].st_size\t{:#x}", idx, symtab.st_size);
        }

        for (size_t idx = 0; idx < elf.get_dyn64_num(); idx++) {
            Elf64_Dyn dyn = elf.get_dyn64(idx);
            std::println("dyn[{}].d_tag\t{:#x}", idx, dyn.d_tag);
            std::println("dyn[{}].d_val\t{}", idx, ((dyn.d_tag == DT_NEEDED) || (dyn.d_tag == DT_SONAME) || (dyn.d_tag == DT_RPATH) || (dyn.d_tag == DT_RUNPATH)) ? elf.get_dyn_string(dyn.d_un.d_val) : std::format("{:#x}", dyn.d_un.d_val));
        }

    } catch (const std::exception& ex) {
        try {
            std::println(stderr, "exception caught: {}", ex.what());
        } catch (...) {}
        return 1;
    }

    return 0;
}
