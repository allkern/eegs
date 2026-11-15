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

#pragma once

#include <cstdint>

#include "logger.hpp"

namespace iris::wega::pif3 {

inline constexpr uint32_t BASE = 0x1f814000;
inline constexpr uint32_t END = 0x1f814fff;
inline constexpr uint32_t SIZE = 0x1000;

inline constexpr uint32_t REG_ID = 0x000;
inline constexpr uint32_t REG_BOOT_MODE = 0x130;

inline constexpr uint16_t CHIP_ID = 0x81ac;
inline constexpr uint8_t BOOT_MODE_ROM = 0x08;

struct Pif3 {
    uint8_t regs[SIZE];

    logger::Logger* logger = nullptr;
    size_t logger_id = 0;
};

Pif3* create(logger::Logger* logger);
void reset(Pif3* pif3);
uint64_t read8(Pif3* pif3, uint32_t addr);
uint64_t read16(Pif3* pif3, uint32_t addr);
uint64_t read32(Pif3* pif3, uint32_t addr);
void write8(Pif3* pif3, uint32_t addr, uint64_t data);
void write16(Pif3* pif3, uint32_t addr, uint64_t data);
void write32(Pif3* pif3, uint32_t addr, uint64_t data);
void destroy(Pif3* pif3);

}
