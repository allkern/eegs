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

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace iris::net {

struct Session;

}

namespace iris::updater {

constexpr int MANIFEST_FORMAT = 1;
constexpr size_t MANIFEST_MAX_SIZE = 256 * 1024;

struct Version {
    std::vector <int> numbers;
    std::string label;
    int commits = 0;
    bool dirty = false;
    bool valid = false;
};

struct Asset {
    std::string url;
    uint64_t size = 0;
    std::string sha512;
};

struct ChangelogEntry {
    std::string commit;
    std::string subject;
};

struct Manifest {
    std::string version_text;
    Version version;
    std::string notes;
    int64_t date = 0;
    std::vector <ChangelogEntry> changelog;
    std::unordered_map <std::string, Asset> assets;
};

struct CheckResult {
    bool ok = false;
    bool available = false;
    Manifest manifest;
    std::string error;
};

enum InstallStage {
    INSTALL_IDLE,
    INSTALL_PREPARING,
    INSTALL_DOWNLOADING,
    INSTALL_VERIFYING,
    INSTALL_INSTALLING
};

struct InstallProgress {
    InstallStage stage = INSTALL_IDLE;
    int64_t received = 0;
    int64_t total = 0;
};

struct InstallResult {
    bool ok = false;
    bool cancelled = false;
    std::string error;
    std::filesystem::path executable;
};

struct Checker;
struct Installer;

Version parse_version(std::string_view text);
int compare_versions(const Version& a, const Version& b);
const Version& current_version();
int64_t current_version_date();
bool is_release_build();
bool supported();
bool enabled();
std::string platform_key();
std::string release_page_url(const Manifest& manifest);
std::string commit_url(std::string_view commit);
std::string sha512_hex(const void* data, size_t size);
bool verify_signature(std::string_view data, std::string_view signature_hex, std::span <const std::string_view> keys);
bool verify_signature(std::string_view data, std::string_view signature_hex);
bool parse_manifest(std::string_view data, Manifest* manifest, std::string* error);
bool fetch_manifest(net::Session* session, Manifest* manifest, std::string* error);
Checker* create_checker();
void destroy_checker(Checker* checker);
bool start_check(Checker* checker);
bool is_checking(Checker* checker);
bool poll_check(Checker* checker, CheckResult* result);
std::string install_blocker(const Manifest& manifest);
void remove_leftovers();
bool has_backup();
bool restore_backup(std::filesystem::path* executable, std::string* error);
Installer* create_installer();
void destroy_installer(Installer* installer);
bool start_install(Installer* installer, const Manifest& manifest);
void cancel_install(Installer* installer);
bool is_installing(Installer* installer);
InstallProgress install_progress(Installer* installer);
bool poll_install(Installer* installer, InstallResult* result);
bool relaunch(const std::filesystem::path& executable);

}
