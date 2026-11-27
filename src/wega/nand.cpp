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

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

#include <libdeflate.h>

#include "md5.hpp"
#include "nand.hpp"

namespace iris::wega::nand {

inline constexpr uint32_t CRAMFS_MAGIC = 0x28cd3d45;
inline constexpr size_t CRAMFS_PAGE = 4096;
inline constexpr size_t CRAMFS_ROOT = 0x40;
inline constexpr int MAX_DEPTH = 32;

inline constexpr uint32_t MODE_TYPE = 0xf000;
inline constexpr uint32_t MODE_DIR = 0x4000;
inline constexpr uint32_t MODE_FILE = 0x8000;
inline constexpr uint32_t MODE_LINK = 0xa000;

inline constexpr uint8_t ATTR_VOLUME = 0x08;
inline constexpr uint8_t ATTR_DIR = 0x10;
inline constexpr uint8_t ATTR_LFN = 0x0f;

struct Context {
    logger::Logger* logger;
    size_t logger_id;
    libdeflate_decompressor* decompressor;
};

struct Fat {
    const std::vector <uint8_t>* image;
    size_t fat_offset;
    size_t root_offset;
    size_t root_entries;
    size_t data_offset;
    size_t cluster_size;
    size_t cluster_count;
};

struct Entry {
    std::string name;
    bool directory;
    uint32_t cluster;
    uint32_t size;
};

static uint16_t rd16(const uint8_t* p) {
    return p[0] | (p[1] << 8);
}

static uint32_t rd32(const uint8_t* p) {
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint32_t rd32be(const uint8_t* p) {
    return ((uint32_t)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3];
}

static bool read_file(const std::string& path, std::vector <uint8_t>& buf) {
    FILE* file = fopen(path.c_str(), "rb");

    if (!file) {
        return false;
    }

    fseek(file, 0, SEEK_END);

    long size = ftell(file);

    fseek(file, 0, SEEK_SET);

    if (size < 0) {
        fclose(file);

        return false;
    }

    buf.resize((size_t)size);

    size_t read = size ? fread(buf.data(), 1, (size_t)size, file) : 0;

    fclose(file);

    return read == (size_t)size;
}

static std::string md5_hex(const uint8_t* data, size_t size) {
    md5::Md5 md5;

    md5::init(&md5);
    md5::update(&md5, data, size);
    md5::finalize(&md5);

    static const char digits[] = "0123456789abcdef";

    std::string hex;

    for (uint8_t byte : md5.digest) {
        hex += digits[byte >> 4];
        hex += digits[byte & 0xf];
    }

    return hex;
}

static bool equals_nocase(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) {
        return false;
    }

    for (size_t i = 0; i < a.size(); i++) {
        if (std::tolower((unsigned char)a[i]) != std::tolower((unsigned char)b[i])) {
            return false;
        }
    }

    return true;
}

static bool safe_name(const std::string& name) {
    if (name.empty() || name == "." || name == "..") {
        return false;
    }

    for (char c : name) {
        if ((unsigned char)c < 0x20 || c == '/' || c == '\\' || c == ':') {
            return false;
        }
    }

    return true;
}

static void decode_ftl(const std::vector <uint8_t>& nand1, const std::vector <uint8_t>& nand2, std::vector <uint8_t>& image, Result* result) {
    image.assign(BLOCK_SIZE * BLOCK_COUNT, 0);

    std::vector <uint8_t> block(BLOCK_SIZE);

    size_t used = 0;

    auto is_zero = [](uint8_t b) { return b == 0; };

    for (size_t i = 0; i < BLOCK_COUNT; i++) {
        size_t base = i * PAGES_PER_BLOCK * PAGE_SIZE;

        const uint8_t* oob1 = &nand1[base + PAGE_DATA];
        const uint8_t* oob2 = &nand2[base + PAGE_DATA];

        if (std::all_of(oob1, oob1 + PAGE_OOB, is_zero) || std::all_of(oob2, oob2 + PAGE_OOB, is_zero)) {
            result->bad_blocks++;

            continue;
        }

        size_t lbn = oob2[OOB_LBN] | (oob1[OOB_LBN] << 8);

        if (lbn >= BLOCK_COUNT) {
            continue;
        }

        for (size_t page = 0; page < PAGES_PER_BLOCK; page++) {
            const uint8_t* d1 = &nand1[base + page * PAGE_SIZE];
            const uint8_t* d2 = &nand2[base + page * PAGE_SIZE];

            uint8_t* dst = &block[page * PAGE_DATA * 2];

            for (size_t n = 0; n < PAGE_DATA; n++) {
                dst[n * 2 + 0] = d2[n];
                dst[n * 2 + 1] = d1[n];
            }
        }

        uint8_t* out = &image[lbn * BLOCK_SIZE];

        for (size_t w = 0; w < BLOCK_SIZE; w += 4) {
            out[w + 0] = block[w + 3];
            out[w + 1] = block[w + 2];
            out[w + 2] = block[w + 1];
            out[w + 3] = block[w + 0];
        }

        result->mapped_blocks++;

        used = std::max(used, (lbn + 1) * BLOCK_SIZE);
    }

    image.resize(used);
}

static bool open_fat(Context* ctx, const std::vector <uint8_t>& image, Fat* fat) {
    if (image.size() < 0x200 || image[0x1fe] != 0x55 || image[0x1ff] != 0xaa) {
        return false;
    }

    size_t part = (size_t)rd32(&image[0x1c6]) * 0x200;

    if (part + 0x200 > image.size()) {
        return false;
    }

    const uint8_t* bpb = &image[part];

    size_t bps = rd16(bpb + 11);
    size_t spc = bpb[13];
    size_t rsv = rd16(bpb + 14);
    size_t nfat = bpb[16];
    size_t nroot = rd16(bpb + 17);
    size_t total = rd16(bpb + 19) ? rd16(bpb + 19) : rd32(bpb + 32);
    size_t fatsz = rd16(bpb + 22);

    if (bps != 0x200 || !spc || !nfat || !fatsz || !nroot) {
        return false;
    }

    fat->image = &image;
    fat->fat_offset = part + rsv * bps;
    fat->root_offset = fat->fat_offset + nfat * fatsz * bps;
    fat->root_entries = nroot;
    fat->data_offset = fat->root_offset + nroot * 32;
    fat->cluster_size = spc * bps;
    fat->cluster_count = (total * bps) / fat->cluster_size + 2;

    if (fat->data_offset > image.size()) {
        return false;
    }

    return true;
}

static bool read_chain(const Fat* fat, uint32_t cluster, size_t size, std::vector <uint8_t>& out) {
    const std::vector <uint8_t>& image = *fat->image;

    out.clear();

    size_t guard = 0;

    while (cluster >= 2 && cluster < 0xfff8 && out.size() < size) {
        if (++guard > fat->cluster_count) {
            return false;
        }

        size_t offset = fat->data_offset + (cluster - 2) * fat->cluster_size;

        if (offset + fat->cluster_size > image.size()) {
            return false;
        }

        out.insert(out.end(), image.begin() + offset, image.begin() + offset + fat->cluster_size);

        size_t link = fat->fat_offset + (size_t)cluster * 2;

        if (link + 2 > image.size()) {
            return false;
        }

        cluster = rd16(&image[link]);
    }

    if (size == std::numeric_limits <size_t>::max()) {
        return true;
    }

    if (out.size() < size) {
        return false;
    }

    out.resize(size);

    return true;
}

static std::vector <Entry> parse_dir(const uint8_t* raw, size_t size) {
    static const int lfn_offsets[] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 };

    std::vector <Entry> entries;

    std::string lfn;

    for (size_t i = 0; i + 32 <= size; i += 32) {
        const uint8_t* e = raw + i;

        if (e[0] == 0) {
            break;
        }

        if (e[0] == 0xe5) {
            lfn.clear();

            continue;
        }

        if (e[11] == ATTR_LFN) {
            std::string part;

            for (int offset : lfn_offsets) {
                uint16_t c = rd16(e + offset);

                if (c == 0 || c == 0xffff) {
                    break;
                }

                part += c < 0x80 ? (char)c : '_';
            }

            lfn = part + lfn;

            continue;
        }

        if (e[11] & ATTR_VOLUME) {
            lfn.clear();

            continue;
        }

        std::string name = lfn;

        lfn.clear();

        if (name.empty()) {
            std::string base((const char*)e, 8);
            std::string ext((const char*)e + 8, 3);

            base.erase(base.find_last_not_of(' ') + 1);
            ext.erase(ext.find_last_not_of(' ') + 1);

            name = ext.empty() ? base : base + "." + ext;
        }

        if (name == "." || name == "..") {
            continue;
        }

        entries.push_back({ name, (e[11] & ATTR_DIR) != 0, rd16(e + 26), rd32(e + 28) });
    }

    return entries;
}

static const Entry* find_entry(const std::vector <Entry>& entries, const std::string& name) {
    for (const Entry& entry : entries) {
        if (equals_nocase(entry.name, name)) {
            return &entry;
        }
    }

    return nullptr;
}

static bool list_dir(const Fat* fat, const Entry& dir, std::vector <Entry>& entries) {
    std::vector <uint8_t> raw;

    if (!read_chain(fat, dir.cluster, std::numeric_limits <size_t>::max(), raw)) {
        return false;
    }

    entries = parse_dir(raw.data(), raw.size());

    return true;
}

static bool copy_fat_dir(Context* ctx, const Fat* fat, const Entry& dir, memfs::Node* out, int depth) {
    if (depth > MAX_DEPTH) {
        return false;
    }

    std::vector <Entry> entries;

    if (!list_dir(fat, dir, entries)) {
        return false;
    }

    for (const Entry& entry : entries) {
        if (!safe_name(entry.name)) {
            iris_warning(ctx, "Skipping unsafe name \"{}\"", entry.name);

            continue;
        }

        if (entry.directory) {
            memfs::NodePtr child = memfs::add_dir(out, entry.name, true);

            if (!child || !copy_fat_dir(ctx, fat, entry, child.get(), depth + 1)) {
                return false;
            }

            continue;
        }

        std::vector <uint8_t> data;

        if (!read_chain(fat, entry.cluster, entry.size, data) || !memfs::add_file(out, entry.name, std::move(data), true)) {
            iris_error(ctx, "Couldn't copy \"{}\"", entry.name);

            return false;
        }
    }

    return true;
}

static bool cramfs_file(Context* ctx, const std::vector <uint8_t>& image, size_t size, size_t offset, std::vector <uint8_t>& out) {
    size_t blocks = (size + CRAMFS_PAGE - 1) / CRAMFS_PAGE;

    if (offset + blocks * 4 > image.size()) {
        return false;
    }

    size_t start = offset + blocks * 4;

    std::vector <uint8_t> page(CRAMFS_PAGE);

    out.clear();
    out.reserve(blocks * CRAMFS_PAGE);

    for (size_t n = 0; n < blocks; n++) {
        size_t end = rd32be(&image[offset + n * 4]);

        if (end < start || end > image.size()) {
            return false;
        }

        size_t actual = CRAMFS_PAGE;

        if (end == start) {
            std::fill(page.begin(), page.end(), 0);
        } else if (libdeflate_zlib_decompress(ctx->decompressor, &image[start], end - start, page.data(), CRAMFS_PAGE, &actual) != LIBDEFLATE_SUCCESS) {
            return false;
        }

        out.insert(out.end(), page.begin(), page.begin() + actual);

        start = end;
    }

    if (out.size() < size) {
        return false;
    }

    out.resize(size);

    return true;
}

static bool cramfs_dir(Context* ctx, const std::vector <uint8_t>& image, size_t offset, size_t size, memfs::Node* out, int depth) {
    if (depth > MAX_DEPTH || offset + size > image.size()) {
        return false;
    }

    size_t end = offset + size;

    while (offset + 12 <= end) {
        uint32_t mode = rd32be(&image[offset + 0]) >> 16;
        uint32_t file_size = rd32be(&image[offset + 4]) >> 8;
        uint32_t w2 = rd32be(&image[offset + 8]);

        size_t name_size = (size_t)(w2 >> 26) * 4;
        size_t data = (size_t)(w2 & 0x3ffffff) * 4;

        if (offset + 12 + name_size > end) {
            return false;
        }

        const char* raw_name = (const char*)&image[offset + 12];

        std::string name(raw_name, strnlen(raw_name, name_size));

        offset += 12 + name_size;

        if (!safe_name(name)) {
            // iris_warning(ctx, "Skipping unsafe name \"{}\"", name);

            continue;
        }

        switch (mode & MODE_TYPE) {
            case MODE_DIR: {
                memfs::NodePtr child = memfs::add_dir(out, name, false);

                if (!child) {
                    return false;
                }

                if (data && file_size && !cramfs_dir(ctx, image, data, file_size, child.get(), depth + 1)) {
                    return false;
                }
            } break;

            case MODE_FILE: {
                std::vector <uint8_t> contents;

                if (file_size && !cramfs_file(ctx, image, file_size, data, contents)) {
                    iris_error(ctx, "Couldn't decompress \"{}\"", name);

                    return false;
                }

                if (!memfs::add_file(out, name, std::move(contents), false)) {
                    return false;
                }
            } break;

            case MODE_LINK: {
                // iris_debug(ctx, "symlink \"{}\"", name);
            } break;

            default: {
                // iris_debug(ctx, "special  \"{}\" (mode {:o})", name, mode);
            } break;
        }
    }

    return true;
}

static bool extract_cramfs(Context* ctx, const std::vector <uint8_t>& image, memfs::Node* out) {
    if (image.size() < CRAMFS_ROOT + 12 || rd32be(image.data()) != CRAMFS_MAGIC) {
        iris_error(ctx, "Not a big-endian CRAMFS image");

        return false;
    }

    uint32_t mode = rd32be(&image[CRAMFS_ROOT + 0]) >> 16;
    uint32_t size = rd32be(&image[CRAMFS_ROOT + 4]) >> 8;
    uint32_t w2 = rd32be(&image[CRAMFS_ROOT + 8]);

    if ((mode & MODE_TYPE) != MODE_DIR) {
        iris_error(ctx, "CRAMFS root isn't a directory");

        return false;
    }

    return cramfs_dir(ctx, image, (size_t)(w2 & 0x3ffffff) * 4, size, out, 0);
}

static bool verify_checksum(Context* ctx, const std::vector <uint8_t>& sums, const std::string& name, const std::vector <uint8_t>& data) {
    std::string text(sums.begin(), sums.end());

    std::string target = "/" + name;

    size_t pos = 0;

    while (pos < text.size()) {
        size_t eol = text.find('\n', pos);

        if (eol == std::string::npos) {
            eol = text.size();
        }

        std::string line = text.substr(pos, eol - pos);

        pos = eol + 1;

        size_t space = line.find(' ');

        if (space == std::string::npos) {
            continue;
        }

        std::string hash = line.substr(0, space);
        std::string path = line.substr(line.find_first_not_of(' ', space));

        path.erase(path.find_last_not_of("\r ") + 1);

        if (path != target) {
            continue;
        }

        std::string actual = md5_hex(data.data(), data.size());

        if (actual != hash) {
            return false;
        }

        return true;
    }

    return true;
}

static bool read_fat_file(Context* ctx, const Fat* fat, const std::vector <Entry>& dir, const std::string& name, std::vector <uint8_t>& out) {
    const Entry* entry = find_entry(dir, name);

    if (!entry || entry->directory) {
        iris_error(ctx, "NAND filesystem has no \"{}\"", name);

        return false;
    }

    if (!read_chain(fat, entry->cluster, entry->size, out)) {
        iris_error(ctx, "Couldn't read \"{}\"", name);

        return false;
    }

    return true;
}

static bool extract(Context* ctx, const std::vector <uint8_t>& image, memfs::Fs* fs) {
    Fat fat;

    if (!open_fat(ctx, image, &fat)) {
        return false;
    }

    std::vector <Entry> top = parse_dir(&image[fat.root_offset], fat.root_entries * 32);

    std::vector <uint8_t> eg_sony, eg_fixed;

    if (!read_fat_file(ctx, &fat, top, "cramfsimage.eg_sony", eg_sony)) {
        return false;
    }

    if (!read_fat_file(ctx, &fat, top, "cramfsimage.eg_fixed", eg_fixed)) {
        return false;
    }

    const Entry* etc = find_entry(top, "ETC");

    std::vector <Entry> etc_entries;

    if (etc && etc->directory && list_dir(&fat, *etc, etc_entries)) {
        std::vector <uint8_t> sums;

        if (read_fat_file(ctx, &fat, etc_entries, "CHECKSUM.MD5", sums)) {
            if (!verify_checksum(ctx, sums, "cramfsimage.eg_sony", eg_sony)) {
                return false;
            }

            if (!verify_checksum(ctx, sums, "cramfsimage.eg_fixed", eg_fixed)) {
                return false;
            }
        }
    }

    memfs::Node* root = fs->root.get();

    memfs::NodePtr sony = memfs::add_dir(root, DIR_SONY, false);
    memfs::NodePtr fixed = memfs::add_dir(root, DIR_FIXED, false);
    memfs::NodePtr share_dir = memfs::add_dir(root, DIR_SHARE, true);

    if (!extract_cramfs(ctx, eg_sony, sony.get())) {
        return false;
    }

    if (!extract_cramfs(ctx, eg_fixed, fixed.get())) {
        return false;
    }

    const Entry* eg = find_entry(top, "EG");

    std::vector <Entry> eg_entries;

    const Entry* share = nullptr;

    if (eg && eg->directory && list_dir(&fat, *eg, eg_entries)) {
        share = find_entry(eg_entries, "SHARE");
    }

    if (share && share->directory) {
        return copy_fat_dir(ctx, &fat, *share, share_dir.get(), 0);
    }

    return true;
}

memfs::Fs* load(logger::Logger* logger, size_t logger_id, const std::string& nand1, const std::string& nand2, Result* result) {
    Context ctx = { logger, logger_id, nullptr };

    *result = Result();

    std::vector <uint8_t> chip1, chip2;

    if (!read_file(nand1, chip1) || !read_file(nand2, chip2)) {
        return nullptr;
    }

    if (chip1.size() != CHIP_SIZE || chip2.size() != CHIP_SIZE) {
        // dumps have to contain the spare area

        return nullptr;
    }

    std::vector <uint8_t> image;

    decode_ftl(chip1, chip2, image, result);

    chip1 = std::vector <uint8_t>();
    chip2 = std::vector <uint8_t>();

    iris_info(&ctx, "Decoded NAND: {} blocks mapped, {} bad blocks skipped", result->mapped_blocks, result->bad_blocks);

    ctx.decompressor = libdeflate_alloc_decompressor();

    if (!ctx.decompressor) {
        iris_error(&ctx, "Couldn't allocate a decompressor");

        return nullptr;
    }

    memfs::Fs* fs = memfs::create();

    bool ok = extract(&ctx, image, fs);

    libdeflate_free_decompressor(ctx.decompressor);

    if (!ok) {
        memfs::destroy(fs);

        return nullptr;
    }

    result->files = memfs::count_files(fs->root.get());
    result->bytes = memfs::total_size(fs->root.get());

    iris_info(&ctx, "Loaded {} files ({} KiB) from NAND", result->files, result->bytes / 1024);

    return fs;
}

}
