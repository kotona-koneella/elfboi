# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Ensio Bitti
#!/usr/bin/env python3
import sys
from elftools.elf.elffile import ELFFile
from elftools.elf.dynamic import DynamicSection
from elftools.elf.enums import (
    ENUM_E_TYPE, ENUM_E_MACHINE, ENUM_E_VERSION,
    ENUM_P_TYPE_BASE, ENUM_SH_TYPE_BASE, ENUM_D_TAG,
    ENUM_ST_INFO_BIND, ENUM_ST_INFO_TYPE, ENUM_ST_VISIBILITY, ENUM_ST_SHNDX,
)

NEEDED_TAGS = {'DT_NEEDED', 'DT_SONAME', 'DT_RPATH', 'DT_RUNPATH'}

_REVERSE_ENUM = {}
for table in (ENUM_E_TYPE, ENUM_E_MACHINE, ENUM_E_VERSION,
              ENUM_P_TYPE_BASE, ENUM_SH_TYPE_BASE, ENUM_D_TAG, ENUM_ST_SHNDX):
    _REVERSE_ENUM.update(table)


def emit(key, value):
    print(f"{key}\t{value}")


def raw(value):
    if isinstance(value, int):
        return hex(value)
    if isinstance(value, str):
        return hex(_REVERSE_ENUM[value])
    raise TypeError(f"don't know how to make {value!r} raw — add a handler for {type(value)}")


def raw_st_other(other):
    return (other['local'] << 2) | ENUM_ST_VISIBILITY[other['visibility']]


def dump_ehdr(elf):
    for field in ('e_type', 'e_machine', 'e_version', 'e_entry', 'e_phoff',
                  'e_shoff', 'e_flags', 'e_ehsize', 'e_phentsize', 'e_phnum',
                  'e_shentsize', 'e_shnum', 'e_shstrndx'):
        emit(f"ehdr.{field}", raw(elf.header[field]))


def dump_phdrs(elf):
    for i, seg in enumerate(elf.iter_segments()):
        h = seg.header
        for field in ('p_type', 'p_flags', 'p_offset', 'p_vaddr', 'p_paddr',
                      'p_filesz', 'p_memsz', 'p_align'):
            emit(f"phdr[{i}].{field}", raw(h[field]))


def dump_shdrs(elf):
    for i, sec in enumerate(elf.iter_sections()):
        h = sec.header
        emit(f"shdr[{i}].sh_name", sec.name)
        for field in ('sh_type', 'sh_flags', 'sh_addr', 'sh_offset', 'sh_size',
                      'sh_link', 'sh_info', 'sh_addralign', 'sh_entsize'):
            emit(f"shdr[{i}].{field}", raw(h[field]))


def dump_symtab(elf, section_name, label):
    sec = elf.get_section_by_name(section_name)
    if sec is None:
        return
    for i, sym in enumerate(sec.iter_symbols()):
        emit(f"{label}[{i}].st_name", sym.name)
        info = sym.entry['st_info']
        st_info = (ENUM_ST_INFO_BIND[info['bind']] << 4) | ENUM_ST_INFO_TYPE[info['type']]
        emit(f"{label}[{i}].st_info", raw(st_info))
        emit(f"{label}[{i}].st_other", raw(raw_st_other(sym.entry['st_other'])))
        for field in ('st_shndx', 'st_value', 'st_size'):
            emit(f"{label}[{i}].{field}", raw(sym.entry[field]))


def dump_dynamic(elf):
    for sec in elf.iter_sections():
        if not isinstance(sec, DynamicSection):
            continue
        for i, tag in enumerate(sec.iter_tags()):
            emit(f"dyn[{i}].d_tag", raw(tag.entry.d_tag))
            if tag.entry.d_tag in NEEDED_TAGS:
                emit(f"dyn[{i}].d_val", tag.needed if hasattr(tag, 'needed') else tag.soname)
            else:
                emit(f"dyn[{i}].d_val", raw(tag.entry.d_val))
        break


def main():
    with open(sys.argv[1], 'rb') as f:
        elf = ELFFile(f)
        dump_ehdr(elf)
        dump_phdrs(elf)
        dump_shdrs(elf)
        dump_symtab(elf, '.dynsym', 'dynsym')
        dump_symtab(elf, '.symtab', 'symtab')
        dump_dynamic(elf)


if __name__ == '__main__':
    main()
