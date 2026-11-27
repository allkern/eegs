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

/*  wega/nand.h - Sony WEGA HVX SF board NAND decoder

    Notes: The NAND is a pair of Toshiba TC58DVM92 chips, one contains
           even bytes and the other one contains odd bytes so in order
           to get raw blocks we need to interleave the dumps

           Filesystem
           ----------
           The decoded image is an MBR disk with a single FAT16 partition
           with 32 KiB clusters

           Path                     Description
           cramfsimage.eg_sony      EEGS software (main.elf, .rel apps, XML)
           cramfsimage.eg_fixed     EEGS assets (fonts, images)
           EG/SHARE/                Files the EEGS board can write to
           ETC/CHECKSUM.MD5         MD5 sums of the CRAMFS images

           There are a couple more cramfs images that the SF board uses but
           we don't care about them because we HLE the SF board

           The CRAMFS images are big endian and zlib compressed
*/

#pragma once

#include <cstddef>
#include <string>

#include "logger.hpp"
#include "shared/memfs.hpp"

namespace iris::wega::nand {

inline constexpr size_t PAGE_DATA = 512;
inline constexpr size_t PAGE_OOB = 16;
inline constexpr size_t PAGE_SIZE = PAGE_DATA + PAGE_OOB;
inline constexpr size_t BLOCK_SIZE = 0x8000;
inline constexpr size_t PAGES_PER_BLOCK = BLOCK_SIZE / PAGE_DATA / 2;
inline constexpr size_t BLOCK_COUNT = 4096;
inline constexpr size_t CHIP_SIZE = BLOCK_COUNT * PAGES_PER_BLOCK * PAGE_SIZE;
inline constexpr size_t OOB_LBN = 4;

inline constexpr const char* DIR_SONY = "sony";
inline constexpr const char* DIR_FIXED = "fixed";
inline constexpr const char* DIR_SHARE = "share";

struct Result {
    int mapped_blocks = 0;
    int bad_blocks = 0;
    size_t files = 0;
    size_t bytes = 0;
};

memfs::Fs* load(logger::Logger* logger, size_t logger_id, const std::string& nand1, const std::string& nand2, Result* result);

}
