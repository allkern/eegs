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

#include <cstring>
#include <new>

#include "pif3.hpp"

namespace iris::wega::pif3 {

Pif3* create(logger::Logger* logger) {
    Pif3* pif3 = new Pif3();

    pif3->logger = logger;
    pif3->logger_id = logger::register_source(logger, "pif3");

    reset(pif3);

    return pif3;
}

void reset(Pif3* pif3) {
    std::memset(pif3->regs, 0, sizeof(pif3->regs));

    pif3->regs[REG_ID + 0] = CHIP_ID & 0xff;
    pif3->regs[REG_ID + 1] = CHIP_ID >> 8;
    pif3->regs[REG_BOOT_MODE] = BOOT_MODE_ROM;
}

static uint64_t read(Pif3* pif3, uint32_t addr, int bytes) {
    uint32_t offset = (addr - BASE) & (SIZE - 1);

    uint32_t value = 0;

    for (int i = 0; i < bytes; i++) {
        value |= (uint32_t)pif3->regs[(offset + i) & (SIZE - 1)] << (i * 8);
    }

    // iris_debug(pif3, "Read{} {:03x} -> {:0{}x}", bytes * 8, offset, value, bytes * 2);

    return value;
}

static void write(Pif3* pif3, uint32_t addr, uint64_t data, int bytes) {
    uint32_t offset = (addr - BASE) & (SIZE - 1);

    // iris_debug(pif3, "Write{} {:03x} <- {:0{}x}", bytes * 8, offset, (uint32_t)data, bytes * 2);

    for (int i = 0; i < bytes; i++) {
        pif3->regs[(offset + i) & (SIZE - 1)] = (data >> (i * 8)) & 0xff;
    }
}

uint64_t read8(Pif3* pif3, uint32_t addr) {
    return read(pif3, addr, 1);
}

uint64_t read16(Pif3* pif3, uint32_t addr) {
    return read(pif3, addr, 2);
}

uint64_t read32(Pif3* pif3, uint32_t addr) {
    return read(pif3, addr, 4);
}

void write8(Pif3* pif3, uint32_t addr, uint64_t data) {
    write(pif3, addr, data, 1);
}

void write16(Pif3* pif3, uint32_t addr, uint64_t data) {
    write(pif3, addr, data, 2);
}

void write32(Pif3* pif3, uint32_t addr, uint64_t data) {
    write(pif3, addr, data, 4);
}

void destroy(Pif3* pif3) {
    delete pif3;
}

}
