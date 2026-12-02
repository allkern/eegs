/*
    This file is part of the Iris PlayStation 2 emulator project.
    Hosted at https://github.com/allkern/iris

    MIT License

    Copyright (c) 2026 Allkern/Lycoder (Lisandro Alarcón)

    Permission is hereby granted, free of charge, to any person obtaining a copy
    of this software and associated documentation files (the "Software"), to deal
    in the Software without restriction, including without limitation the rights
    to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
    copies of the Software, and to permit persons to whom the Software is
    furnished to do so, subject to the following conditions:

    The above copyright notice and this permission notice shall be included in all
    copies or substantial portions of the Software.

    THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
    IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
    FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
    AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
    LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
    OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
    SOFTWARE.
*/

#include <cstdlib>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <algorithm>

#include "iris.hpp"

#ifdef __linux__
#include <elf.h>
#else
#include "elf.h"
#endif

#include "ps2.hpp"

namespace iris::elf {

static bool in_bounds(size_t size, uint64_t offset, uint64_t length) {
    return offset <= size && length <= size - offset;
}

static void build_index(Instance* iris) {
    std::vector <Symbol>& symbols = iris->debug.symbols;

    iris->debug.symbol_index.clear();

    for (size_t i = 0; i < symbols.size(); i++) {
        auto [it, inserted] = iris->debug.symbol_index.try_emplace(symbols[i].name, i);

        if (!inserted && !symbols[it->second].global && symbols[i].global) {
            it->second = i;
        }
    }
}

static void replace_symbols(Instance* iris, std::vector <uint8_t> strtab, std::vector <Symbol> symbols) {
    std::vector <std::string> breakpoint_symbols;

    for (const Breakpoint& b : iris->debug.breakpoints) {
        breakpoint_symbols.push_back(b.symbol ? b.symbol : "");
    }

    iris->debug.strtab = std::move(strtab);
    iris->debug.symbols = std::move(symbols);
    iris->debug.symbol_generation++;

    build_index(iris);

    for (size_t i = 0; i < iris->debug.breakpoints.size(); i++) {
        Breakpoint& b = iris->debug.breakpoints[i];

        if (!b.symbol) {
            continue;
        }

        const Symbol* sym = find_symbol(iris, breakpoint_symbols[i]);

        b.symbol = sym && sym->addr == b.addr ? sym->name : nullptr;
    }
}

static bool load_symbols_from_memory(Instance* iris, const char* buf, size_t size) {
    if (!buf || size < sizeof(Elf32_Ehdr) || memcmp(buf, "\x7f" "ELF", 4) != 0) {
        iris_error(&iris->log.elf, "Invalid ELF magic number");

        return false;
    }

    const Elf32_Ehdr* ehdr = (const Elf32_Ehdr*)buf;

    if (ehdr->e_shnum && (ehdr->e_shentsize < sizeof(Elf32_Shdr) || !in_bounds(size, ehdr->e_shoff, (uint64_t)ehdr->e_shnum * ehdr->e_shentsize))) {
        iris_error(&iris->log.elf, "Invalid section header table");

        return false;
    }

    auto section = [&](int i) {
        return (const Elf32_Shdr*)(buf + ehdr->e_shoff + (i * ehdr->e_shentsize));
    };

    const Elf32_Shdr* symtab = nullptr;

    for (int i = 0; i < ehdr->e_shnum; i++) {
        if (section(i)->sh_type == SHT_SYMTAB) {
            symtab = section(i);

            break;
        }
    }

    if (!symtab || !symtab->sh_size) {
        iris_warning(&iris->log.elf, "No symbol table found");

        replace_symbols(iris, {}, {});

        return true;
    }

    if (symtab->sh_entsize < sizeof(Elf32_Sym) || !in_bounds(size, symtab->sh_offset, symtab->sh_size) || symtab->sh_link >= ehdr->e_shnum) {
        iris_error(&iris->log.elf, "Invalid symbol table");

        return false;
    }

    const Elf32_Shdr* strhdr = section(symtab->sh_link);

    if (strhdr->sh_type != SHT_STRTAB || !in_bounds(size, strhdr->sh_offset, strhdr->sh_size)) {
        iris_error(&iris->log.elf, "Invalid symbol string table");

        return false;
    }

    std::vector <uint8_t> strtab(buf + strhdr->sh_offset, buf + strhdr->sh_offset + strhdr->sh_size);

    strtab.push_back(0);

    std::vector <Symbol> symbols;

    size_t count = symtab->sh_size / symtab->sh_entsize;

    for (size_t i = 0; i < count; i++) {
        const Elf32_Sym* sym = (const Elf32_Sym*)(buf + symtab->sh_offset + (i * symtab->sh_entsize));

        int type = ELF32_ST_TYPE(sym->st_info);

        if (type != STT_FUNC && type != STT_OBJECT) {
            continue;
        }

        if (sym->st_shndx == SHN_UNDEF || !sym->st_name || sym->st_name >= strhdr->sh_size) {
            continue;
        }

        Symbol symbol;

        symbol.name = (char*)(strtab.data() + sym->st_name);
        symbol.addr = sym->st_value;
        symbol.size = sym->st_size;
        symbol.func = type == STT_FUNC;
        symbol.global = ELF32_ST_BIND(sym->st_info) != STB_LOCAL;

        symbols.push_back(symbol);
    }

    size_t funcs = std::count_if(symbols.begin(), symbols.end(), [](const Symbol& s) { return s.func; });

    iris_info(&iris->log.elf, "Loaded {} symbols ({} functions, {} data)", symbols.size(), funcs, symbols.size() - funcs);

    replace_symbols(iris, std::move(strtab), std::move(symbols));

    return true;
}

bool load_symbols_from_disc(Instance* iris) {
    if (!iris->ps2 || !iris->ps2->cdvd || !iris->ps2->cdvd->disc) {
        iris_error(&iris->log.elf, "No disc loaded");

        return false;
    }

    size_t size = 0;

    char* elf = iop::disc::read_boot_elf(iris->ps2->cdvd->disc, &size);

    if (!elf) {
        replace_symbols(iris, {}, {});

        return false;
    }

    bool ok = load_symbols_from_memory(iris, elf, size);

    free(elf);

    return ok;
}

bool load_symbols_from_file(Instance* iris, std::string path) {
    if (path.empty()) {
        iris_error(&iris->log.elf, "No file path provided");

        return false;
    }

    FILE* file = fopen(path.c_str(), "rb");

    if (!file) {
        iris_error(&iris->log.elf, "Failed to open file {}", path.c_str());

        return false;
    }

    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    fseek(file, 0, SEEK_SET);

    if (size <= 0) {
        fclose(file);

        iris_error(&iris->log.elf, "Failed to read file {}", path.c_str());

        return false;
    }

    std::vector <char> buf(size);

    size_t read = fread(buf.data(), 1, buf.size(), file);

    fclose(file);

    return load_symbols_from_memory(iris, buf.data(), read);
}

const Symbol* find_symbol(Instance* iris, std::string_view name) {
    auto it = iris->debug.symbol_index.find(name);

    if (it == iris->debug.symbol_index.end()) {
        return nullptr;
    }

    return &iris->debug.symbols[it->second];
}

const Symbol* find_symbol_at(Instance* iris, uint32_t addr) {
    const Symbol* best = nullptr;

    for (const Symbol& sym : iris->debug.symbols) {
        uint64_t end = (uint64_t)sym.addr + std::max <uint32_t>(sym.size, 1);

        if (addr < sym.addr || addr >= end) {
            continue;
        }

        if (!best || sym.addr > best->addr) {
            best = &sym;
        }
    }

    return best;
}

}
