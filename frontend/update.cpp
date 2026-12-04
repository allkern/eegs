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
#include <cstdlib>
#include <cstring>
#include <optional>

#define TOML_EXCEPTIONS 0
#include <toml++/toml.hpp>

#include <fmt/format.h>

#include "monocypher.h"
#include "optional/monocypher-ed25519.h"

#include "config.hpp"
#include "net.hpp"
#include "update.hpp"

#ifndef IRIS_UPDATER
#define IRIS_UPDATER 0
#endif

namespace iris::updater {

static constexpr const char* MANIFEST_URL = "https://github.com/allkern/iris/releases/latest/download/latest.toml";
static constexpr const char* SIGNATURE_URL = "https://github.com/allkern/iris/releases/latest/download/latest.toml.sig";

static const std::vector <std::string_view> trusted_keys = {
    "4bdef6e411041e5b6c5e6450dbd42c0cbb2eb955d165a8e7efa769969c64baaa",
    "dbddff7ea4b2bf0c5130b9bf3318ca94e6f1dae0b5234ea27a50e6d7b4fd4725"
};

static std::string_view trim(std::string_view text) {
    while (!text.empty() && isspace((unsigned char)text.front())) {
        text.remove_prefix(1);
    }

    while (!text.empty() && isspace((unsigned char)text.back())) {
        text.remove_suffix(1);
    }

    return text;
}

static int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;

    return -1;
}

static bool is_hex(std::string_view text) {
    return !text.empty() && std::all_of(text.begin(), text.end(), [](char c) { return hex_value(c) >= 0; });
}

static bool is_digits(std::string_view text) {
    return !text.empty() && std::all_of(text.begin(), text.end(), [](char c) { return c >= '0' && c <= '9'; });
}

static bool decode_hex(std::string_view hex, uint8_t* out, size_t size) {
    if (hex.size() != size * 2) {
        return false;
    }

    for (size_t i = 0; i < size; i++) {
        int hi = hex_value(hex[i * 2]);
        int lo = hex_value(hex[i * 2 + 1]);

        if (hi < 0 || lo < 0) {
            return false;
        }

        out[i] = (uint8_t)((hi << 4) | lo);
    }

    return true;
}

static std::vector <std::string_view> split(std::string_view text, char sep) {
    std::vector <std::string_view> parts;

    size_t start = 0;

    while (true) {
        size_t end = text.find(sep, start);

        parts.push_back(text.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start));

        if (end == std::string_view::npos) {
            return parts;
        }

        start = end + 1;
    }
}

Version parse_version(std::string_view text) {
    Version version;

    std::vector <std::string_view> parts = split(trim(text), '-');

    if (parts.back() == "dirty") {
        version.dirty = true;

        parts.pop_back();
    }

    if (parts.size() >= 3) {
        std::string_view count = parts[parts.size() - 2];
        std::string_view hash = parts.back();

        const bool is_count = is_digits(count) && count.size() <= 6;
        const bool is_hash = hash.size() > 1 && hash[0] == 'g' && is_hex(hash.substr(1));

        if (is_count && is_hash) {
            version.commits = atoi(std::string(count).c_str());

            parts.resize(parts.size() - 2);
        }
    }

    if (parts.empty()) {
        return version;
    }

    for (std::string_view number : split(parts[0], '.')) {
        if (!is_digits(number) || number.size() > 6) {
            return version;
        }

        version.numbers.push_back(atoi(std::string(number).c_str()));
    }

    for (size_t i = 1; i < parts.size(); i++) {
        if (parts[i].empty()) {
            return version;
        }

        for (char c : parts[i]) {
            if (!isalnum((unsigned char)c) && c != '.') {
                return version;
            }
        }

        if (i > 1) {
            version.label += '-';
        }

        version.label += parts[i];
    }

    version.valid = true;

    return version;
}

static int label_rank(std::string_view label) {
    if (label.empty()) return 4;
    if (label.starts_with("alpha")) return 0;
    if (label.starts_with("beta")) return 1;
    if (label.starts_with("rc")) return 2;

    return 3;
}

int compare_versions(const Version& a, const Version& b) {
    size_t count = (std::max)(a.numbers.size(), b.numbers.size());

    for (size_t i = 0; i < count; i++) {
        int x = i < a.numbers.size() ? a.numbers[i] : 0;
        int y = i < b.numbers.size() ? b.numbers[i] : 0;

        if (x != y) {
            return x < y ? -1 : 1;
        }
    }

    int ra = label_rank(a.label);
    int rb = label_rank(b.label);

    if (ra != rb) {
        return ra < rb ? -1 : 1;
    }

    if (a.label != b.label) {
        return a.label < b.label ? -1 : 1;
    }

    if (a.commits != b.commits) {
        return a.commits < b.commits ? -1 : 1;
    }

    return 0;
}

const Version& current_version() {
    static const Version version = parse_version(STR(_IRIS_VERSION));

    return version;
}

bool is_release_build() {
    const Version& version = current_version();

    return version.valid && !version.commits && !version.dirty;
}

std::string platform_key() {
#if defined(_WIN32)
#if defined(_M_ARM64) || defined(__aarch64__)
    return "windows-arm64";
#else
    return "windows-amd64";
#endif
#elif defined(__APPLE__)
    return "macos-universal";
#elif defined(__linux__)
#if defined(__aarch64__)
    std::string key = "linux-aarch64";
#elif defined(__x86_64__)
    std::string key = "linux-x86_64";
#else
    return "";
#endif

    const char* appimage = getenv("APPIMAGE");

    if (appimage && appimage[0]) {
        key += "-appimage";
    }

    return key;
#else
    return "";
#endif
}

bool enabled() {
    return IRIS_UPDATER && is_release_build() && !trusted_keys.empty() && !platform_key().empty();
}

std::string sha512_hex(const void* data, size_t size) {
    uint8_t hash[64];

    crypto_sha512(hash, (const uint8_t*)data, size);

    std::string hex;

    hex.reserve(128);

    for (uint8_t b : hash) {
        hex += fmt::format("{:02x}", b);
    }

    return hex;
}

bool verify_signature(std::string_view data, std::string_view signature_hex, std::span <const std::string_view> keys) {
    uint8_t signature[64];

    if (!decode_hex(trim(signature_hex), signature, sizeof(signature))) {
        return false;
    }

    for (std::string_view key_hex : keys) {
        uint8_t key[32];

        if (!decode_hex(key_hex, key, sizeof(key))) {
            continue;
        }

        if (!crypto_ed25519_check(signature, key, (const uint8_t*)data.data(), data.size())) {
            return true;
        }
    }

    return false;
}

bool verify_signature(std::string_view data, std::string_view signature_hex) {
    return verify_signature(data, signature_hex, trusted_keys);
}

bool parse_manifest(std::string_view data, Manifest* manifest, std::string* error) {
    toml::parse_result result = toml::parse(data);

    if (!result) {
        *error = fmt::format("couldn't parse the manifest: {}", result.error().description());

        return false;
    }

    toml::table& tbl = result.table();

    if (tbl["format"].value_or<int64_t>(0) != MANIFEST_FORMAT) {
        *error = "unsupported manifest format";

        return false;
    }

    std::optional <std::string> version = tbl["version"].value<std::string>();

    if (!version) {
        *error = "the manifest has no version";

        return false;
    }

    Manifest out;

    out.version_text = *version;
    out.version = parse_version(*version);
    out.notes = tbl["notes"].value_or<std::string>("");

    if (!out.version.valid || out.version.commits || out.version.dirty) {
        *error = fmt::format("the manifest's version \"{}\" isn't a release version", *version);

        return false;
    }

    toml::table* assets = tbl["assets"].as_table();

    if (!assets) {
        *error = "the manifest has no assets";

        return false;
    }

    for (auto&& [key, node] : *assets) {
        toml::table* entry = node.as_table();

        Asset asset;

        if (entry) {
            asset.url = (*entry)["url"].value_or<std::string>("");
            asset.size = (uint64_t)std::max<int64_t>((*entry)["size"].value_or<int64_t>(0), 0);
            asset.sha512 = (*entry)["sha512"].value_or<std::string>("");
        }

        const bool https = asset.url.starts_with("https://");

        if (!https || !asset.size || asset.sha512.size() != 128 || !is_hex(asset.sha512)) {
            *error = fmt::format("the manifest's \"{}\" asset is invalid", key.str());

            return false;
        }

        out.assets.emplace(std::string(key.str()), std::move(asset));
    }

    *manifest = std::move(out);

    return true;
}

static std::string request_error(const net::DownloadResult& result, const char* what) {
    if (!result.error.empty()) {
        return fmt::format("couldn't download the {}: {}", what, result.error);
    }

    return fmt::format("couldn't download the {}: HTTP {}", what, result.status);
}

bool fetch_manifest(Manifest* manifest, std::string* error) {
    net::Session* session = net::open_session();

    net::DownloadResult data = net::download(session, MANIFEST_URL);
    net::DownloadResult signature = { 0, "", "" };

    if (data.status == 200 && data.error.empty()) {
        signature = net::download(session, SIGNATURE_URL);
    }

    net::close_session(session);

    if (data.status != 200 || !data.error.empty()) {
        *error = request_error(data, "update manifest");

        return false;
    }

    if (signature.status != 200 || !signature.error.empty()) {
        *error = request_error(signature, "update manifest signature");

        return false;
    }

    if (data.body.size() > MANIFEST_MAX_SIZE) {
        *error = "the update manifest is too large";

        return false;
    }

    if (!verify_signature(data.body, signature.body)) {
        *error = "the update manifest's signature is invalid";

        return false;
    }

    return parse_manifest(data.body, manifest, error);
}

}
