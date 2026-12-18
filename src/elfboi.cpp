// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Ensio Bitti
#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <format>
#include <print>
#include <ranges>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <elf.h>
#include <unistd.h>
#include <sys/ioctl.h>

#include "elf_file.hpp"
#include "output.hpp"
#include "version.hpp"


namespace {
    // decode e_type
    std::string_view get_etype_str(size_t e_type) {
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
                return "<UNKNOWN>";
        }
    }


    // decode e_machine
    std::string get_emachine_str(size_t e_machine) {
        switch(e_machine) {
            case EM_386:
                return std::format("x86 ({:#04x})", e_machine);
            case  EM_X86_64:
                return std::format("x86-64 ({:#04x})", e_machine);
            case EM_ARM:
                return std::format("Arm ({:#04x})", e_machine);
            case EM_AARCH64:
                return std::format("ARM64 ({:#04x})", e_machine);
            default:
                return std::format("Other ({:#04x})", e_machine);
        }
    }


    // decode sh_type
    std::string_view get_shtype_str(size_t sh_type) {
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
                return "<UNKNOWN>";
        }
    }


    // decode d_tag
    std::string_view get_dtag_str(size_t d_tag) {
        switch (d_tag) {
            case DT_NULL:
                return "DT_NULL";
            case DT_NEEDED:
                return "DT_NEEDED";
            case DT_PLTRELSZ:
                return "DT_PLTRELSZ";
            case DT_PLTGOT:
                return "DT_PLTGOT";
            case DT_HASH:
                return "DT_HASH";
            case DT_STRTAB:
                return "DT_STRTAB";
            case DT_SYMTAB:
                return "DT_SYMTAB";
            case DT_RELA:
                return "DT_RELA";
            case DT_RELASZ:
                return "DT_RELASZ";
            case DT_RELAENT:
                return "DT_RELAENT";
            case DT_RELCOUNT:
                return "DT_RELCOUNT";
            case DT_STRSZ:
                return "DT_STRSZ";
            case DT_SYMENT:
                return "DT_SYMENT";
            case DT_INIT:
                return "DT_INIT";
            case DT_INIT_ARRAY:
                return "DT_INIT_ARRAY";
            case DT_INIT_ARRAYSZ:
                return "DT_INIT_ARRAYSZ";
            case DT_FINI:
                return "DT_FINI";
            case DT_FINI_ARRAY:
                return "DT_FINI_ARRAY";
            case DT_FINI_ARRAYSZ:
                return "DT_FINI_ARRAYSZ";
            case DT_SONAME:
                return "DT_SONAME";
            case DT_RPATH:
                return "DT_RPATH";
            case DT_RUNPATH:
                return "DT_RUNPATH";
            case DT_SYMBOLIC:
                return "DT_SYMBOLIC";
            case DT_REL:
                return "DT_REL";
            case DT_RELSZ:
                return "DT_RELSZ";
            case DT_RELENT:
                return "DT_RELENT";
            case DT_PLTREL:
                return "DT_PLTREL";
            case DT_DEBUG:
                return "DT_DEBUG";
            case DT_TEXTREL:
                return "DT_TEXTREL";
            case DT_JMPREL:
                return "DT_JMPREL";
            case DT_LOPROC:
                return "DT_LOPROC";
            case DT_HIPROC:
                return "DT_HIPROC";
            case DT_GNU_HASH:
                return "DT_GNU_HASH";
            case DT_FLAGS:
                return "DT_FLAGS";
            case DT_BIND_NOW:
                return "DT_BIND_NOW";
            default:
                return "<UNKOWN>";
        }
    }


    // decode p_flags
    std::string get_pflags_str(size_t p_flags) {
        std::string tmp;
        ((p_flags & PF_R) != 0) ? tmp +="R" : tmp += "-";
        ((p_flags & PF_W) != 0) ? tmp +="W" : tmp += "-";
        ((p_flags & PF_X) != 0) ? tmp +="X" : tmp += "-";

        return tmp;
    }


    // decode p_type
    std::string_view get_ptype_str(size_t p_type) {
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
                return "<UNKOWN>";
        }
    }


    // decode r_type
    std::string_view get_rtype_str(size_t r_type) {
        switch (r_type) {
            case R_X86_64_64:
                return "R_X86_64_64";
            case R_X86_64_GLOB_DAT:
                return "R_X86_64_GLOB_DAT";
            case R_X86_64_RELATIVE:
                return "R_X86_64_RELATIVE";
            case R_X86_64_IRELATIVE:
                return "R_X86_64_IRELATIVE";
            case R_X86_64_JUMP_SLOT:
                return "R_X86_64_JUMP_SLOT";
            case R_X86_64_COPY:
                return "R_X86_64_COPY";
            case R_X86_64_NONE:
                return "R_X86_64_NONE";
            default:
                return "<UNKNOWN>";
        }
    }


    // decode sh_flags
    std::string get_shflags_str(const size_t sh_flags) {
        std::string tmp;
        if ((sh_flags & SHF_WRITE) != 0) { tmp += "W"; }
        if ((sh_flags & SHF_ALLOC) != 0) { tmp += "A"; }
        if ((sh_flags & SHF_EXECINSTR) != 0) { tmp += "X"; }
        if ((sh_flags & SHF_MERGE) != 0) { tmp += "M"; }
        if ((sh_flags & SHF_STRINGS) != 0) { tmp += "S"; }
        if ((sh_flags & SHF_TLS) != 0){ tmp += "T"; }

        return tmp;
    }


    // decode st_info
    std::string get_stinfo_str(size_t st_info) {
        const size_t binding = (st_info >> 4);
        const size_t type = (st_info & 0xf);
        std::string tmp;

        switch(binding) {
            case STB_LOCAL:
                tmp = "LOCAL/";
                break;
            case STB_GLOBAL:
                tmp = "GLOBAL/";
                break;
            case STB_WEAK:
                tmp = "WEAK/";
                break;
            default:
                tmp = "<ERROR>/";
        }

        switch (type) {
            case STT_NOTYPE:
                tmp += "NOTYPE";
                break;
            case STT_OBJECT:
                tmp += "OBJECT";
                break;
            case STT_FUNC:
                tmp += "FUNC";
                break;
            case STT_SECTION:
                tmp += "SECTION";
                break;
            case STT_FILE:
                tmp += "FILE";
                break;
            case STT_GNU_IFUNC:
                tmp += "GNU_IFUNC";
                break;
            default:
                tmp += "<ERROR>";
        }

        return tmp;
    }


    // print & format Elf64_Ehdr
    void print_header(const Elf64_Ehdr hdr) {
        std::print("Magic: ");
        for (auto byte : hdr.e_ident) {
            std::print("{:02x} ", byte);
        }
        std::println();

        std::println("e_type: {}", get_etype_str(hdr.e_type));
        std::println("e_machine: {}", get_emachine_str(hdr.e_machine));
        std::println("e_version: {:#010x}", hdr.e_version);
        std::println("e_entry: {:#010x}", hdr.e_entry);
        std::println("e_phoff: {:#010x}", hdr.e_phoff);
        std::println("e_shoff: {:#010x}", hdr.e_shoff);
        std::println("e_flags: {:#010x}", hdr.e_flags);
        std::println("e_ehsize: {:#06x}", hdr.e_ehsize);
        std::println("e_phentsize: {:#06x}", hdr.e_phentsize);
        std::println("e_phnum: {:#06x}", hdr.e_phnum);
        std::println("e_shentsize: {:#06x}", hdr.e_shentsize);
        std::println("e_shnum: {:#06x}", hdr.e_shnum);
        std::println("e_shstrndx: {:#06x}", hdr.e_shstrndx);
    }


    // print & format Elf64_Phdr
    void print_header(const Elf64_Phdr hdr) {
        std::println("| {:<15} | {:>7} | {:#018x} | {:#018x} | {:#018x} | {:#018x} | {:#018x} | {:#018x} |",
                get_ptype_str(hdr.p_type), get_pflags_str(hdr.p_flags), hdr.p_offset, hdr.p_vaddr, hdr.p_paddr, hdr.p_filesz,
                hdr.p_memsz, hdr.p_align);
    }


    // print & format Elf64_Shdr
    void print_header(const Elf64_Shdr hdr) {
        std::println(" {:<15} | {:>8} | {:#018x} | {:#018x} | {:#018x} | {:#018x} | {:#018x} | {:#018x} | {:#018x} |",
                get_shtype_str(hdr.sh_type), get_shflags_str(hdr.sh_flags), hdr.sh_addr, hdr.sh_offset, hdr.sh_size,
                hdr.sh_link, hdr.sh_info, hdr.sh_addralign, hdr.sh_entsize);
    }


    // print & format Elf64_Dyn
    void print_dyn_entry(const Elf64_Dyn dyn) {
        std::print("| {:#018x} {:>13} | {:018x}", dyn.d_tag, "(" + std::string(get_dtag_str(dyn.d_tag)) + ")", dyn.d_un.d_val);
    }


    // print & yormat Elf64_Sym
    void print_symbol(const Elf64_Sym smb) {
        std::print("| {:<15} |     {:#04x} |   {:#06x} | {:#016x} | {:#016x} | ", get_stinfo_str(smb.st_info), smb.st_other, smb.st_shndx, smb.st_value, smb.st_size);
    }

    void print_scroll_middle(size_t col_width, std::string text) {
        std::println("{:<6}{:<{}}{:<6}", "   | ", text,  col_width - 8, " |   ");
    }

    void print_scroll_top(size_t col_width, std::string title) {
        std::vector<std::string> left_side{
            R"art(  __)art",
            R"art( /\ )art",
            R"art(|  |)art",
            R"art( \_|)art",
        };

        std::vector<std::string> right_side {
            R"art(    )art",
            R"art(\   )art",
            R"art( |  )art",
            R"art( |  )art",
        };

        bool swap_char{false};
        for(auto [left, right] : std::views::zip(left_side, right_side)) {
            std::string filler = swap_char ? std::string(col_width - 6, ' ') : std::string(col_width - 6, '_');
            std::println("{}{}{}", left, filler, right);
            swap_char = true;
        }

        print_scroll_middle(col_width, std::format("{:^{}}", title, col_width - 10));
        print_scroll_middle(col_width, "");
        print_scroll_middle(col_width, "");
    }

    void print_scroll_bottom(size_t col_width) {
        std::vector<std::string> left_side {
           R"art(   |    )art",
           R"art(   |   /)art",
           R"art(    \_/_)art"
        };

        std::vector<std::string> right_side {
            R"art(|__)art",
            R"art(  /)art",
            R"art(_/ )art"
        };

        bool char_toggle{true};
        for (auto [left, right] : std::views::zip(left_side, right_side)) {
            std::string filler = char_toggle ? std::string(col_width - 9, '_') : std::string(col_width - 9, ' ');
            std::println("{}{}{}", left, filler, right);
            char_toggle ^= 1;
        }
    }

    void help_banner() {
        auto color_substr = [](std::string text, size_t color_begin, size_t color_end, size_t color) {
            if (color_begin < color_end) {
                text.insert(std::min(color_end, text.size()), "\x1b[0m");
                text.insert(color_begin, std::format("\x1b[{}m",  color));
            }
            return text;
        };

        enum class colors : uint8_t { RED = 31, GREEN = 32, YELLOW = 33, CYAN = 36, WHITE = 37,
                                     RED_HI = 91, GREEN_HI = 92, YELLOW_HI = 93, CYAN_HI = 96, WHITE_HI = 97 };

        struct opts_text{ std::string opt_short; std::string opt_long; std::string opt_desc; };

        const std::vector<opts_text> opts_list{
            { "-i", "--input", "inspect target-file" },
            { "-h", "--elf_header", "print Elf64_Ehdr"},
            { "-p", "--program_header", "print Elf64_Phdr" },
            { "-s", "--section_header", "print Elf64_Shdr" },
            { "-S", "--symbols", "print Elf64_Sym symbols" },
            { "-d", "--dynamic", "print Elf64_Dyn entries" },
            { "-r", "--reloc_entries", "print Elf64_Rela entries"},
            { "-v", "--version", "print version information" },
            { "-L", "--layout", "visualize ELF file structure" },
            { "-?" ,"--help", "print this help page" },
            { "", "", "" },
            { "-E", "--exec", "load and execute target-file" },
            { "", "--hook target:hook", "intercept target function with hook" },
            { "", "--patch pattern:payload", "match pattern in segments and patch with payload" },
            { "", "--block_symbols symbol", "abort load if binary imports symbol" },
            { "", "--ignore_errors", "tolerate unresolved symbols" },
            { "-q", "--quiet", "suppress elfboi's own output" },
            { "", "", "" }
        };

        std::array<size_t, 3> col_width = { 0, 0 ,0 };
        for (const auto& opt : opts_list) {
            col_width[0] = std::max(col_width[0], opt.opt_long.size());
            col_width[1] = std::max(col_width[1], opt.opt_desc.size());
            col_width[2] = std::max(col_width[2], col_width[0] + col_width[1] + 10);
        }

        std::vector<std::string> seasons_greetings{
            R"art(              ,-----O          )art",
            R"art( EXECUTABLE  /   ,~""          )art",
            R"art(            /     \    LINKABLE)art",
            R"art(           /_-----_\           )art",
            R"art(FORMAT   ,/ o     o \,         )art",
            R"art(         ( )   ^   ( )   BINARY)art",
            R"art(         ", (IIIII) ,"         )art",
            R"art( OBJECT    \ \_m_/ /           )art",
            R"art(            \_____/  INSPEKTOR )art"
        };

        const size_t logo_width = seasons_greetings.front().size();

        std::vector<std::string> banner_color;
        if (isatty(STDOUT_FILENO) && output::colorterm) {
            banner_color.push_back(color_substr(seasons_greetings.at(0), 20, 21, std::to_underlying(colors::YELLOW_HI)));
            banner_color.at(0) = color_substr(banner_color.at(0), 14, 20, std::to_underlying(colors::RED));
            banner_color.push_back(color_substr(seasons_greetings.at(1), 13, 21, std::to_underlying(colors::RED)));
            banner_color.at(1) = color_substr(banner_color.at(1), 1, 11, std::to_underlying(colors::GREEN_HI));
            banner_color.push_back(color_substr(seasons_greetings.at(2), 22, 31, std::to_underlying(colors::RED_HI)));
            banner_color.at(2) = color_substr(banner_color.at(2), 12, 19, std::to_underlying(colors::RED));
            banner_color.push_back(seasons_greetings.at(3));
            banner_color.at(3) = color_substr(banner_color.at(3), 11, 20, std::to_underlying(colors::RED));
            banner_color.push_back(color_substr(seasons_greetings.at(4), 12, 19, std::to_underlying(colors::CYAN_HI)));
            banner_color.at(4) = color_substr(banner_color.at(4), 0, 6, std::to_underlying(colors::RED));
            banner_color.push_back(color_substr(seasons_greetings.at(5), 25, 31, std::to_underlying(colors::GREEN)));
            banner_color.push_back(color_substr(seasons_greetings.at(6), 13, 18, std::to_underlying(colors::WHITE_HI)));
            banner_color.push_back(color_substr(seasons_greetings.at(7), 15, 16, std::to_underlying(colors::RED_HI)));
            banner_color.at(7) = color_substr(banner_color.at(7), 1, 7, std::to_underlying(colors::GREEN_HI));
            banner_color.push_back(color_substr(seasons_greetings.at(8), 21, 30, std::to_underlying(colors::RED_HI)));
        } else {
            banner_color = seasons_greetings;
        }

        std::println("Usage: elfboi <options> -i|-E target-file [target-args]");
        std::println("Options:");
        for (auto opt : opts_list) {
            std::println("{:^4} {:<{}} {:<{}}", opt.opt_short, opt.opt_long, col_width[0] + 2, opt.opt_desc, 5);
        }

        struct winsize ws{};
        if(ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0) {
        }

        if (ws.ws_col > col_width[2] - 20 + logo_width) {
            std::print("\x1b[{}A", opts_list.size() - 3);
            for (auto row : banner_color) {
                std::print("\x1b[{}C", col_width[2] - 20);
                std::println("{}", row);
            }
            std::print("\x1b[{}B", (opts_list.size() - 2 - banner_color.size()));
        }
    }


    std::vector<unsigned char> string2hex(const std::string& text) {
        std::vector<unsigned char> out;
        size_t idx = 0;

        while (idx != std::string::npos) {
            size_t new_idx = text.find(' ', idx);

            unsigned char byteval{};
            std::string word = text.substr(idx, new_idx - idx);
            auto ret = std::from_chars(word.data(), word.data() + word.size(), byteval, 16);

            if (ret.ec == std::errc::invalid_argument) {
                std::println(stderr, "error: not a valid number!");
                std::exit(1);
            } else if (ret.ec == std::errc::result_out_of_range) {
                std::println(stderr, "error: result out of range!");
                std::exit(1);
            }
            out.push_back(byteval);

            if (new_idx == std::string::npos) { break; }
            idx = ++new_idx;
        }

        return out;
    }
}

int main(int argc, char** argv) {

    bool print_ehdr{false};
    bool print_phdr{false};
    bool print_shdr{false};
    bool print_sym{false};
    bool print_help{false};
    bool print_dyn{false};
    bool print_reloc{false};
    bool print_ver{false};
    bool exec_elf{false};
    bool print_layout{false};

    if (argc <= 1) {
        print_help = true;
    }

    const char* no_color = std::getenv("NO_COLOR");
    if (no_color != nullptr && no_color[0] != '\0') {
        output::colorterm = false;
    }

    std::string input_file_name;
    exec_opts config;
    std::vector<char*> target_argv{};

    for (int idx = 1; idx < argc; idx++) {
        if ((strcmp(argv[idx], "-d") == 0) || (strcmp(argv[idx], "--dynamic") == 0)) {
            print_dyn = true;
            continue;
        }

        if ((strcmp(argv[idx], "-h") == 0) || (strcmp(argv[idx], "--elf_header") == 0)) {
            print_ehdr = true;
            continue;
        }

        if ((strcmp(argv[idx], "-p") == 0) || (strcmp(argv[idx], "--program_header") == 0)) {
            print_phdr = true;
            continue;
        }

        if ((strcmp(argv[idx], "-r") == 0) || (strcmp(argv[idx], "--reloc_entries") == 0)) {
            print_reloc = true;
            continue;
        }

        if ((strcmp(argv[idx], "-s") == 0) || (strcmp(argv[idx], "--section_header") == 0)) {
            print_shdr = true;
            continue;
        }

        if ((strcmp(argv[idx], "-S") == 0) || (strcmp(argv[idx], "--symbols") == 0)) {
            print_sym = true;
            continue;
        }

        if ((strcmp(argv[idx], "-L") == 0) || (strcmp(argv[idx], "--layout") == 0)) {
            print_layout = true;
            continue;
        }

        if ((strcmp(argv[idx], "-q") == 0) || (strcmp(argv[idx], "--quiet") == 0)) {
            output::quiet = true;
            continue;
        }

        if ((strcmp(argv[idx], "-E") == 0) || (strcmp(argv[idx], "--exec") == 0)) {
            idx++;
            if ((idx) == argc) {
                std::println(stderr, "error: missing args for exec target!");
                return 1;
            }

            while(argv[idx] != nullptr) {
                target_argv.push_back(argv[idx]);
                idx++;
            }
            target_argv.push_back(nullptr);
            input_file_name = target_argv[0];
            exec_elf = true;
            break;
        }

        if ((strcmp(argv[idx], "-v") == 0) || (strcmp(argv[idx], "--version") == 0)) {
            print_ver = true;
            continue;
        }

        if ((strcmp(argv[idx], "-?") == 0) || (strcmp(argv[idx], "--help") == 0)) {
            print_help = true;
            continue;
        }

        if ((strcmp(argv[idx], "-i") == 0) || (strcmp(argv[idx], "--input") == 0)) {
            if (idx + 1 < argc) {
                input_file_name = argv[idx + 1];
                idx++;
            } else {
                std::println(stderr, "error: input file name missing!");
                return 1;
            }
            continue;
        }

        if (strcmp(argv[idx], "--ignore_errors") == 0) {
            config.ignore_err = true;
            continue;
        }

        if (strcmp(argv[idx], "--hook") == 0) {
            if (idx + 1 < argc) {
                const std::string tmp = argv[idx + 1];
                idx++;
                const size_t pos = tmp.find(':');
                if (pos == std::string::npos) {
                    std::println("Usage: --hook function_to_hook:path_to_hook");
                    return 1;
                }
                if (!config.hook_target) {
                    config.hook_target.emplace();
                }

                if (!config.hook_func) {
                    config.hook_func.emplace();
                }
                config.hook_target->push_back(tmp.substr(0, pos));
                config.hook_func->push_back(tmp.substr(pos + 1));
            } else {
                std::println(stderr, "error: hook string missing!");
                return 1;
            }
            continue;
        }

        if (strcmp(argv[idx], "--patch") == 0) {
            if (idx + 1 < argc) {
                const std::string tmp = argv[idx + 1];
                idx++;
                const size_t pos = tmp.find(':');
                if (pos == std::string::npos) {
                    std::println("Usage: --patch \"<match bytes>:<write bytes>\"");
                    return 1;
                }

                if (config.patch_pattern && config.patch_payload) {
                    output::msg(output::msg_type::EB_WARN, "note: only the last --patch is applied");
                }

                config.patch_pattern = string2hex(tmp.substr(0, pos));
                config.patch_payload = string2hex(tmp.substr(pos + 1));

                if (config.patch_payload->size() > config.patch_pattern->size()) {
                    std::println(stderr, "error: payload can not be longer than the search pattern");
                    return 1;
                }
            } else {
                std::println(stderr, "error: patch string missing!");
                return 1;
            }
            continue;
        }

        if (strcmp(argv[idx], "--block_symbols") == 0) {
            if (idx + 1 < argc) {
                const std::string tmp = argv[idx + 1];
                idx++;
                size_t old_idx = 0;

                while(old_idx != std::string::npos) {
                    size_t new_idx = tmp.find(',', old_idx);
                    config.blocklist.push_back(tmp.substr(old_idx, new_idx - old_idx));
                    if (new_idx == std::string::npos) { break; }
                    old_idx = ++new_idx;
                }
            } else {
                std::println(stderr, "error: block_symbols string missing!");
                return 1;
            }
            continue;
        }

        std::println(stderr, "Check arguments: {}", argv[idx]);
        return 1;
    }

    if (!(print_help || print_ver)) {
        if (input_file_name.empty()) { std::println(stderr, "error: input file name needed!"); return 1; }
    }

    try {
        if (print_help) {
            help_banner();
            return 0;
        }

        if (print_ver) {
            std::println("elfboi version: {} ({})", ELFBOI_VERSION, ELFBOI_BUILD_DATE);
            return 0;
        }

        ElfFile input_file(input_file_name.c_str());

        if (print_ehdr) {
            const Elf64_Ehdr elf_hdr = input_file.get_ehdr64();
            print_header(elf_hdr);
        }

        if (print_phdr) {
            Elf64_Phdr prog_hdr;
            std::println("|{:^17}|{:^9}|{:^20}|{:^20}|{:^20}|{:^20}|{:^20}|{:^20}|", "p_type", "p_flags", "p_offset", "p_vaddr", "p_paddr", "p_filesz", "p_memsz", "p_align");
            for (size_t prog_idx = 0; prog_idx < input_file.get_program_count(); prog_idx++) {
                prog_hdr = input_file.get_phdr64(prog_idx);
                print_header(prog_hdr);
            }
        }

        if (print_shdr) {
            Elf64_Shdr sect_hdr;
            std::println("|{:^22}|{:^17}|{:^10}|{:^20}|{:^20}|{:^20}|{:^20}|{:^20}|{:^20}|{:^20}|", "sh_name", "sh_type", "sh_flags", "sh_addr", "sh_offset", "sh_size", "sh_link", "sh_info", "sh_addralign", "sh_entsize");
            for (size_t sect_idx = 0; sect_idx < input_file.get_section_count(); sect_idx++) {
                sect_hdr = input_file.get_shdr64(sect_idx);
                std::print("| {:20.20} |", input_file.get_section_name(sect_hdr.sh_name));
                print_header(sect_hdr);
            }
        }

        if (print_sym) {
            Elf64_Sym smb;
            std::println("Dynamic symbols ({} total):", input_file.get_dyn_sym64_num());
            std::println("   | {:^15} |{:^10}|{:^10}|{:^18}|{:^18}|{}", "st_info", "st_other", "st_shndx", "st_value", "st_size", "st_name");
            for (size_t smb_idx = 0; smb_idx < input_file.get_dyn_sym64_num(); smb_idx++) {
                smb = input_file.get_dyn_sym64(smb_idx);
                std::print("#{} ", smb_idx);
                print_symbol(smb);
                std::println("{}", input_file.get_dyn_string(smb.st_name));
            }

            std::println("Symbol table entries ({} total):", input_file.get_sym64_num());
            std::println("   | {:^15} |{:^10}|{:^10}|{:^18}|{:^18}|{}", "st_info", "st_other", "st_shndx", "st_value", "st_size", "st_name");
            for (size_t smb_idx = 0; smb_idx < input_file.get_sym64_num(); smb_idx++) {
                smb = input_file.get_sym64(smb_idx);
                std::print("#{} ", smb_idx);
                print_symbol(smb);
                std::println("{}", input_file.get_symbol_name(smb.st_name));
            }
        }

        if (print_dyn) {
            std::println("{} dynamic entries total.", input_file.get_dyn64_num());

            for (size_t dyn_idx = 0; dyn_idx < input_file.get_dyn64_num(); dyn_idx++) {
                Elf64_Dyn dyn;
                dyn = input_file.get_dyn64(dyn_idx);
                std::print("#{} ", dyn_idx);
                print_dyn_entry(dyn);
                std::println(" {}", (((dyn.d_tag == DT_NEEDED) || (dyn.d_tag == DT_SONAME) || (dyn.d_tag == DT_RPATH) || (dyn.d_tag == DT_RUNPATH)) ? "[" + std::string(input_file.get_dyn_string(dyn.d_un.d_val)) + "]" : ""));
            }
        }

        if (print_reloc) {
            input_file.resolve_deps();

            std::println("{} .rela.dyn entries total.", input_file.get_rela64_num());
            std::println("{:<10} | {:^18} | {:^19} | {:^18} | {}", "offset", "r_info", "r_type", "symbol value", "symbol name");
            for (size_t rela_idx = 0; rela_idx < input_file.get_rela64_num(); rela_idx++) {
                Elf64_Rela rela = input_file.get_rela64(rela_idx);
                ElfFile::rela_entry info;
                try {
                    info = input_file.decode_rela64(rela, 0);
                } catch (unsupported_rtype& err) {
                    info.value = UINT64_MAX;
                }
                if (info.sym_name.empty()) {
                    std::println("{:#010x} | {:#018x} | {:<19} | {:#018x} |", rela.r_offset, rela.r_info, get_rtype_str(ELF64_R_TYPE(rela.r_info)), info.value);
                } else {
                    std::println("{:#010x} | {:#018x} | {:<19} | {:#018x} | {}:{} + {:x}", rela.r_offset, rela.r_info, get_rtype_str(ELF64_R_TYPE(rela.r_info)), info.value, info.sym_name, info.lib_name, rela.r_addend);
                }
            }

            std::println("\n{} .rela.plt relocation entries total.", input_file.get_plt_rela64_num());
            std::println("{:<10} | {:^18} | {:^19} | {:^18} | {}", "offset", "r_info", "r_type", "symbol value", "symbol name");
            for (size_t rela_idx = 0; rela_idx < input_file.get_plt_rela64_num(); rela_idx++) {
                Elf64_Rela rela = input_file.get_plt_rela64(rela_idx);
                ElfFile::rela_entry info;
                try {
                    info = input_file.decode_rela64(rela, 0);
                } catch (unsupported_rtype& err) {
                    info.value = UINT64_MAX;
                }
                if (info.sym_name.empty()) {
                    std::println("{:#010x} | {:#018x} | {:<19} | {:#018x} |", rela.r_offset, rela.r_info, get_rtype_str(ELF64_R_TYPE(rela.r_info)), info.value);
                } else {
                    std::println("{:#010x} | {:#018x} | {:<19} | {:#018x} | {}:{} + {:x}", rela.r_offset, rela.r_info, get_rtype_str(ELF64_R_TYPE(rela.r_info)), info.value, info.sym_name, info.lib_name, rela.r_addend);
                }
            }
        }

        if (print_layout) {
            print_scroll_top(70,"~~ LOADED SEGMENTS ~~");

            size_t num_phdr = input_file.get_program_count();
            size_t num_shdr = input_file.get_section_count();

            const Elf64_Ehdr ehdr = input_file.get_ehdr64();
            for (size_t idx = 0; idx < num_phdr; idx++) {
                const Elf64_Phdr phdr = input_file.get_phdr64(idx);

                if (phdr.p_type == PT_LOAD) {
                    print_scroll_middle(70, std::format("{:<10}   {:<8}  {:<10}   {:<8}  {}", "  offset", "  filesz", "  vaddr", "  memsz", "region"));
                    print_scroll_middle(70, std::format("{:#010x} + {:#08x}  {:#010x} + {:#08x}  {:<15.15}", phdr.p_offset, phdr.p_filesz, phdr.p_vaddr, phdr.p_memsz, std::format("{} [{}]", get_ptype_str(phdr.p_type), get_pflags_str(phdr.p_flags))));
                    print_scroll_middle(70, std::format("{:-^61}", ""));

                    if ((phdr.p_offset == 0) && (sizeof(Elf64_Ehdr) <= phdr.p_filesz)) {
                        print_scroll_middle(70, std::format("{:#010x} + {:#08x}  {:#010x} + {:#08x}  {:<15.15}", 0, sizeof(Elf64_Ehdr), 0, sizeof(Elf64_Ehdr), "ELF64 header"));
                    }

                    bool table_empty{true};

                    for (size_t p_idx = 0; p_idx < num_phdr; p_idx++) {
                        const Elf64_Phdr phdr_inner = input_file.get_phdr64(p_idx);

                        if (phdr_inner.p_memsz != 0) {
                            std::string title_str = (phdr_inner.p_type == PT_LOAD) ?  std::format("{} [{}]", get_ptype_str(phdr_inner.p_type), get_pflags_str(phdr_inner.p_flags)) : std::string(get_ptype_str(phdr_inner.p_type));
                            if ((idx != p_idx) && (phdr.p_vaddr <= phdr_inner.p_vaddr) && (phdr_inner.p_vaddr < phdr.p_vaddr + phdr.p_memsz)) {
                                print_scroll_middle(70, std::format("{:#010x} + {:#08x}  {:#010x} + {:#08x}  {:<15.15}", phdr_inner.p_offset, phdr_inner.p_filesz, phdr_inner.p_vaddr, phdr_inner.p_memsz, title_str));
                                table_empty = false;
                            }
                        }
                    }

                    for (size_t s_idx = 0; s_idx < num_shdr; s_idx++) {
                        const Elf64_Shdr shdr = input_file.get_shdr64(s_idx);

                        if ((shdr.sh_flags & SHF_ALLOC) != 0U) {
                            if ((phdr.p_vaddr <= shdr.sh_addr) && (shdr.sh_addr < phdr.p_vaddr + phdr.p_memsz)) {
                                print_scroll_middle(70, std::format("{:#010x} + {:#08x}  {:#010x} + {:#08x}  {:<15.15}", shdr.sh_offset, (shdr.sh_type == SHT_NOBITS) ? 0 : shdr.sh_size, shdr.sh_addr, shdr.sh_size, input_file.get_section_name(shdr.sh_name)));
                                table_empty = false;
                            }
                        }
                    }

                    if (table_empty) {
                        print_scroll_middle(70, std::format("{:^58}", "<contents not listed: no section headers>"));
                    }

                    print_scroll_middle(70, "");
                }
            }

            if (num_shdr > 0) {
                print_scroll_middle(70, "");
                print_scroll_middle(70, std::format("{:^58}", "~~ NOT LOADED ~~"));
                print_scroll_middle(70, "");
                print_scroll_middle(70, std::format("{:<10}   {:<8}  {}", "  offset", "  filesz", "region"));
                print_scroll_middle(70, std::format("{:-^61}", ""));
            }

            for (size_t s_idx = 0; s_idx < num_shdr; s_idx++) {
                const Elf64_Shdr shdr = input_file.get_shdr64(s_idx);

                if ((shdr.sh_type != SHT_NULL) && (shdr.sh_flags & SHF_ALLOC) == 0) {
                    print_scroll_middle(70, std::format("{:#010x} + {:#08x}  {}", shdr.sh_offset, (shdr.sh_type == SHT_NOBITS) ? 0 : shdr.sh_size, input_file.get_section_name(shdr.sh_name)));
                }
            }
            if (ehdr.e_shnum != 0) {
                print_scroll_middle(70, std::format("{:#010x} + {:#08x}  {} ({} total)", ehdr.e_shoff, ehdr.e_shnum * ehdr.e_shentsize, "ELF section headers", ehdr.e_shnum));
            }
            print_scroll_middle(70, "");
            print_scroll_bottom(70);
        }

        if (exec_elf) {
            input_file.exec(target_argv, config);
        }

    } catch (const std::exception& ex) {
        try {
            std::println(stderr, "MASSIVE ERROR: {}", ex.what());
        } catch (...) {}    // NOLINT(bugprone-empty-catch)
        return 1;
    }

    return 0;
}
