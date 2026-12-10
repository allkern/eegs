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
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

#include <fmt/format.h>

#include "miniz.h"

#include "net.hpp"
#include "update.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <spawn.h>
#include <unistd.h>

extern char** environ;
#endif

#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

namespace iris::updater {

namespace fs = std::filesystem;

static constexpr int ZIP_HOST_UNIX = 3;
static constexpr uint32_t UNIX_TYPE_MASK = 0170000;
static constexpr uint32_t UNIX_TYPE_SYMLINK = 0120000;
static constexpr uint32_t UNIX_PERMISSION_MASK = 0777;
static constexpr uint32_t DEFAULT_FILE_MODE = 0644;
static constexpr uint32_t EXECUTABLE_MODE = 0755;
static constexpr int RETRY_ATTEMPTS = 8;
static constexpr std::chrono::milliseconds RETRY_FIRST_DELAY { 50 };
static constexpr std::chrono::milliseconds RETRY_MAX_DELAY { 1000 };

struct InstallTarget {
    fs::path path;
    fs::path executable;
    bool bundle = false;
};

struct Installer {
    net::Session* session = nullptr;
    std::thread thread;
    std::atomic <int> stage = INSTALL_IDLE;
    std::atomic <bool> done = false;
    std::atomic <bool> cancelled = false;
    std::atomic <int64_t> total = 0;
    bool running = false;
    InstallResult result;
};

static fs::path utf8_path(std::string_view text) {
    return fs::path(std::u8string(text.begin(), text.end()));
}

static std::string path_string(const fs::path& path) {
    std::u8string text = path.u8string();

    return std::string(text.begin(), text.end());
}

static fs::path with_suffix(const fs::path& path, const char* suffix) {
    fs::path result = path;

    result += suffix;

    return result;
}

static bool is_appimage_key(std::string_view key) {
    return key.ends_with("-appimage");
}

static bool is_bundle_key(std::string_view key) {
    return key.starts_with("macos-");
}

static bool executable_path(fs::path* path) {
#if defined(_WIN32)
    std::wstring buffer(MAX_PATH, L'\0');

    while (true) {
        DWORD size = GetModuleFileNameW(nullptr, buffer.data(), (DWORD)buffer.size());

        if (!size) {
            return false;
        }

        if (size < buffer.size()) {
            buffer.resize(size);

            break;
        }

        buffer.resize(buffer.size() * 2);
    }

    *path = fs::path(buffer);

    return true;
#elif defined(__APPLE__)
    uint32_t size = 0;

    _NSGetExecutablePath(nullptr, &size);

    std::string buffer(size, '\0');

    if (_NSGetExecutablePath(buffer.data(), &size) != 0) {
        return false;
    }

    std::error_code ec;

    *path = fs::canonical(buffer.c_str(), ec);

    return !ec;
#elif defined(__linux__)
    std::error_code ec;

    *path = fs::read_symlink("/proc/self/exe", ec);

    return !ec;
#else
    return false;
#endif
}

static bool resolve_target(InstallTarget* target, std::string* error) {
    const std::string key = platform_key();

    if (is_appimage_key(key)) {
        const char* appimage = getenv("APPIMAGE");

        if (!appimage || !appimage[0]) {
            *error = "couldn't find the running AppImage";

            return false;
        }

        target->path = fs::path(appimage);
        target->executable = target->path;

        return true;
    }

    fs::path executable;

    if (!executable_path(&executable)) {
        *error = "couldn't find the running executable";

        return false;
    }

    target->executable = executable;

    if (!is_bundle_key(key)) {
        target->path = executable;

        return true;
    }

    fs::path bundle = executable.parent_path().parent_path().parent_path();

    if (bundle.extension() != ".app") {
        *error = "Iris isn't running from an app bundle";

        return false;
    }

    target->path = bundle;
    target->bundle = true;

    return true;
}

static void remove_path(const fs::path& path) {
    std::error_code ec;

    fs::remove_all(path, ec);
}

template <typename Operation>
static bool with_retries(Operation operation, std::error_code& ec) {
    std::chrono::milliseconds delay = RETRY_FIRST_DELAY;

    for (int attempt = 1; ; attempt++) {
        ec.clear();

        operation(ec);

        if (!ec) {
            return true;
        }

        const bool missing = ec == std::errc::no_such_file_or_directory;
        const bool out_of_attempts = attempt == RETRY_ATTEMPTS;

        if (missing || out_of_attempts) {
            return false;
        }

        std::this_thread::sleep_for(delay);

        delay = std::clamp(delay * 2, RETRY_FIRST_DELAY, RETRY_MAX_DELAY);
    }
}

static bool rename_path(const fs::path& from, const fs::path& to, std::error_code& ec) {
    return with_retries([&](std::error_code& result) { fs::rename(from, to, result); }, ec);
}

static bool remove_path(const fs::path& path, std::error_code& ec) {
    return with_retries([&](std::error_code& result) { fs::remove_all(path, result); }, ec);
}

static bool probe_writable(const InstallTarget& target, std::string* error) {
    const fs::path probe = with_suffix(target.path, ".new");

    remove_path(probe);

    std::ofstream file(probe, std::ios::binary);

    const bool writable = file.is_open();

    file.close();

    remove_path(probe);

    if (!writable) {
        *error = fmt::format("Iris can't write to {}", path_string(target.path.parent_path()));

        return false;
    }

    return true;
}

static bool valid_entry_name(std::string_view name) {
    const bool absolute = name.starts_with('/');
    const bool has_backslash = name.find('\\') != std::string_view::npos;
    const bool has_drive = name.find(':') != std::string_view::npos;

    if (name.empty() || absolute || has_backslash || has_drive) {
        return false;
    }

    if (name.ends_with('/')) {
        name.remove_suffix(1);
    }

    size_t start = 0;

    while (start <= name.size()) {
        size_t end = name.find('/', start);

        if (end == std::string_view::npos) {
            end = name.size();
        }

        std::string_view part = name.substr(start, end - start);

        const bool bad_part = part.empty() || part == "." || part == "..";

        if (bad_part) {
            return false;
        }

        start = end + 1;
    }

    return true;
}

static bool unix_mode(const mz_zip_archive_file_stat& stat, uint32_t* mode) {
    const int host = stat.m_version_made_by >> 8;

    if (host != ZIP_HOST_UNIX) {
        return false;
    }

    *mode = stat.m_external_attr >> 16;

    return *mode != 0;
}

static size_t write_to_stream(void* opaque, mz_uint64, const void* data, size_t size) {
    std::ofstream* file = (std::ofstream*)opaque;

    file->write((const char*)data, (std::streamsize)size);

    return file->good() ? size : 0;
}

static void set_mode(const fs::path& path, uint32_t mode) {
#ifndef _WIN32
    std::error_code ec;

    fs::permissions(path, (fs::perms)(mode & UNIX_PERMISSION_MASK), fs::perm_options::replace, ec);
#endif
}

static bool extract_file(mz_zip_archive* zip, mz_uint index, const fs::path& path, uint32_t mode, std::string* error) {
    std::error_code ec;

    fs::create_directories(path.parent_path(), ec);

    std::ofstream file(path, std::ios::binary | std::ios::trunc);

    if (!file.is_open()) {
        *error = fmt::format("couldn't create {}", path_string(path));

        return false;
    }

    const bool ok = mz_zip_reader_extract_to_callback(zip, index, write_to_stream, &file, 0);

    file.close();

    if (!ok || !file) {
        *error = fmt::format("couldn't extract {}", path_string(path.filename()));

        return false;
    }

    set_mode(path, mode);

    return true;
}

static bool find_single_file(mz_zip_archive* zip, const std::string& key, mz_uint* index, std::string* error) {
    const bool appimage = is_appimage_key(key);
    const char* expected = key.starts_with("windows-") ? "iris.exe" : "iris";

    mz_uint count = mz_zip_reader_get_num_files(zip);
    mz_uint found = 0;

    for (mz_uint i = 0; i < count; i++) {
        mz_zip_archive_file_stat stat;

        if (!mz_zip_reader_file_stat(zip, i, &stat) || stat.m_is_directory) {
            continue;
        }

        std::string_view name = stat.m_filename;

        const bool top_level = name.find('/') == std::string_view::npos;
        const bool matches = appimage ? name.ends_with(".AppImage") : name == expected;

        if (top_level && matches) {
            *index = i;

            found++;
        }
    }

    if (found != 1) {
        *error = "the update package doesn't contain the expected executable";

        return false;
    }

    return true;
}

static bool extract_single_file(mz_zip_archive* zip, const std::string& key, const fs::path& staged, std::string* error) {
    mz_uint index = 0;

    if (!find_single_file(zip, key, &index, error)) {
        return false;
    }

    return extract_file(zip, index, staged, EXECUTABLE_MODE, error);
}

static bool find_bundle_root(mz_zip_archive* zip, std::string* root, std::string* error) {
    mz_uint count = mz_zip_reader_get_num_files(zip);

    for (mz_uint i = 0; i < count; i++) {
        mz_zip_archive_file_stat stat;

        if (!mz_zip_reader_file_stat(zip, i, &stat)) {
            continue;
        }

        std::string_view name = stat.m_filename;

        size_t app = name.find(".app/");

        if (app == std::string_view::npos) {
            continue;
        }

        std::string candidate(name.substr(0, app + 5));

        if (root->empty()) {
            *root = candidate;
        } else if (*root != candidate) {
            *error = "the update package contains more than one app bundle";

            return false;
        }
    }

    if (root->empty()) {
        *error = "the update package doesn't contain an app bundle";

        return false;
    }

    return true;
}

static bool extract_bundle(mz_zip_archive* zip, const fs::path& staged, std::string* error) {
    std::string root;

    if (!find_bundle_root(zip, &root, error)) {
        return false;
    }

    std::error_code ec;

    fs::create_directories(staged, ec);

    if (ec) {
        *error = fmt::format("couldn't create {}", path_string(staged));

        return false;
    }

    mz_uint count = mz_zip_reader_get_num_files(zip);

    for (mz_uint i = 0; i < count; i++) {
        mz_zip_archive_file_stat stat;

        if (!mz_zip_reader_file_stat(zip, i, &stat)) {
            *error = "the update package is damaged";

            return false;
        }

        std::string_view name = stat.m_filename;

        if (!valid_entry_name(name)) {
            *error = fmt::format("the update package contains an invalid path \"{}\"", name);

            return false;
        }

        if (!name.starts_with(root)) {
            continue;
        }

        std::string_view relative = name.substr(root.size());

        if (relative.empty()) {
            continue;
        }

        uint32_t mode = DEFAULT_FILE_MODE;
        const bool has_mode = unix_mode(stat, &mode);

        if (has_mode && (mode & UNIX_TYPE_MASK) == UNIX_TYPE_SYMLINK) {
            *error = "the update package contains a symbolic link";

            return false;
        }

        const fs::path path = staged / utf8_path(relative);

        if (stat.m_is_directory) {
            fs::create_directories(path, ec);

            continue;
        }

        if (!extract_file(zip, i, path, mode, error)) {
            return false;
        }
    }

    return true;
}

static bool extract_package(const std::string& data, const std::string& key, const InstallTarget& target, const fs::path& staged, std::string* error) {
    mz_zip_archive zip;

    mz_zip_zero_struct(&zip);

    if (!mz_zip_reader_init_mem(&zip, data.data(), data.size(), 0)) {
        *error = "the update package isn't a valid zip file";

        return false;
    }

    remove_path(staged);

    const bool ok = target.bundle ?
        extract_bundle(&zip, staged, error) :
        extract_single_file(&zip, key, staged, error);

    mz_zip_reader_end(&zip);

    if (!ok) {
        remove_path(staged);
    }

    return ok;
}

static bool swap_in(const InstallTarget& target, const fs::path& staged, std::string* error) {
    const fs::path old = with_suffix(target.path, ".old");

    std::error_code ec;

    if (!remove_path(old, ec)) {
        *error = fmt::format("couldn't remove the previous backup: {}", ec.message());

        return false;
    }

    if (!rename_path(target.path, old, ec)) {
        *error = fmt::format("couldn't move the current version aside: {}", ec.message());

        return false;
    }

    if (!rename_path(staged, target.path, ec)) {
        *error = fmt::format("couldn't move the new version into place: {}", ec.message());

        std::error_code restore_ec;

        rename_path(old, target.path, restore_ec);

        return false;
    }

    return true;
}

static fs::path relaunch_path(const InstallTarget& target) {
    if (!target.bundle) {
        return target.path;
    }

    return target.path / "Contents" / "MacOS" / target.executable.filename();
}

static std::string lowercase(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return (char)tolower(c); });

    return text;
}

static bool install(Installer* installer, const Manifest& manifest, fs::path* executable, std::string* error) {
    const std::string key = platform_key();

    auto it = manifest.assets.find(key);

    if (it == manifest.assets.end()) {
        *error = "there's no download for this platform";

        return false;
    }

    const Asset& asset = it->second;

    InstallTarget target;

    if (!resolve_target(&target, error) || !probe_writable(target, error)) {
        return false;
    }

    installer->total = (int64_t)asset.size;
    installer->stage = INSTALL_DOWNLOADING;

    net::DownloadOptions options;

    options.max_size = (size_t)asset.size;
    options.long_transfer = true;

    net::DownloadResult download = net::download(installer->session, asset.url, options);

    if (installer->cancelled) {
        return false;
    }

    if (!download.error.empty()) {
        *error = fmt::format("couldn't download the update: {}", download.error);

        return false;
    }

    if (download.status != 200) {
        *error = fmt::format("couldn't download the update: HTTP {}", download.status);

        return false;
    }

    installer->stage = INSTALL_VERIFYING;

    const bool size_matches = download.body.size() == asset.size;

    if (!size_matches || sha512_hex(download.body.data(), download.body.size()) != lowercase(asset.sha512)) {
        *error = "the downloaded update is corrupted";

        return false;
    }

    if (installer->cancelled) {
        return false;
    }

    installer->stage = INSTALL_INSTALLING;

    const fs::path staged = with_suffix(target.path, ".new");

    if (!extract_package(download.body, key, target, staged, error)) {
        return false;
    }

    if (!swap_in(target, staged, error)) {
        remove_path(staged);

        return false;
    }

    *executable = relaunch_path(target);

    return true;
}

static void install_main(Installer* installer, Manifest manifest) {
    InstallResult result;

    result.ok = install(installer, manifest, &result.executable, &result.error);
    result.cancelled = !result.ok && installer->cancelled;

    installer->result = std::move(result);
    installer->done = true;
}

static bool environment_set(const char* name) {
    const char* value = getenv(name);

    return value && value[0];
}

// Flatpak and snap (which we don't distribute yet) get updated automatically
// so we disable the updater for these
static bool is_package_managed([[maybe_unused]] const InstallTarget& target) {
#if defined(__linux__)
    const bool sandboxed = environment_set("FLATPAK_ID") || environment_set("SNAP");
    const std::string path = path_string(target.path);
    const bool system_path = path.starts_with("/usr/") && !path.starts_with("/usr/local/");

    return sandboxed || system_path;
#else
    return false;
#endif
}

// macOS builds should run from the Applications folder in order to be updatable,
// the user has to do this
static bool is_translocated([[maybe_unused]] const InstallTarget& target) {
#if defined(__APPLE__)
    return path_string(target.path).find("/AppTranslocation/") != std::string::npos;
#else
    return false;
#endif
}

std::string install_blocker(const Manifest& manifest) {
    // we'll actually change this in the future, dev builds will become "canary" builds
    // that ship for every GHA run
    if (!enabled()) {
        return "Updates can only be installed on release builds of Iris.";
    }

    if (!manifest.assets.contains(platform_key())) {
        return "This release doesn't include a download for your platform.";
    }

    InstallTarget target;
    std::string error;

    if (!resolve_target(&target, &error)) {
        // ??
        return "Iris couldn't find where it's installed.";
    }

    if (is_package_managed(target)) {
        return "Iris was installed by a package manager, update it from there instead.";
    }

    if (is_translocated(target)) {
        return "Iris is running from a temporary location. Move Iris to the Applications folder to enable updates.";
    }

    if (!probe_writable(target, &error)) {
        const std::string folder = path_string(target.path.parent_path());

        return fmt::format("Iris doesn't have permission to write to {}. Can't install here.", folder);
    }

    return "";
}

void remove_leftovers() {
    if (!supported()) {
        return;
    }

    InstallTarget target;
    std::string error;

    if (!resolve_target(&target, &error)) {
        return;
    }

    remove_path(with_suffix(target.path, ".new"));
    remove_path(with_suffix(target.path, ".swap"));
}

bool has_backup() {
    if (!enabled()) {
        return false;
    }

    InstallTarget target;
    std::string error;

    if (!resolve_target(&target, &error)) {
        return false;
    }

    std::error_code ec;

    return fs::exists(with_suffix(target.path, ".old"), ec);
}

bool restore_backup(fs::path* executable, std::string* error) {
    InstallTarget target;

    if (!resolve_target(&target, error)) {
        return false;
    }

    const fs::path backup = with_suffix(target.path, ".old");
    const fs::path current = with_suffix(target.path, ".swap");

    std::error_code ec;

    if (!fs::exists(backup, ec)) {
        *error = "there's no previous version to restore";

        return false;
    }

    if (!remove_path(current, ec)) {
        *error = fmt::format("couldn't remove {}: {}", path_string(current.filename()), ec.message());

        return false;
    }

    if (!rename_path(target.path, current, ec)) {
        *error = fmt::format("couldn't move the current version: {}", ec.message());

        return false;
    }

    if (!rename_path(backup, target.path, ec)) {
        *error = fmt::format("couldn't move the previous version: {}", ec.message());

        std::error_code restore_ec;

        rename_path(current, target.path, restore_ec);

        return false;
    }

    rename_path(current, backup, ec);

    *executable = relaunch_path(target);

    return true;
}

Installer* create_installer() {
    return new Installer();
}

void destroy_installer(Installer* installer) {
    if (!installer) {
        return;
    }

    if (installer->running) {
        cancel_install(installer);

        installer->thread.join();
    }

    net::close_session(installer->session);

    delete installer;
}

bool start_install(Installer* installer, const Manifest& manifest) {
    if (installer->running) {
        return false;
    }

    net::close_session(installer->session);

    installer->session = net::open_session();
    installer->total = 0;
    installer->stage = INSTALL_PREPARING;
    installer->cancelled = false;
    installer->done = false;
    installer->running = true;
    installer->thread = std::thread(install_main, installer, manifest);

    return true;
}

void cancel_install(Installer* installer) {
    if (!installer->running) {
        return;
    }

    installer->cancelled = true;

    net::cancel(installer->session);
}

bool is_installing(Installer* installer) {
    return installer->running;
}

InstallProgress install_progress(Installer* installer) {
    InstallProgress progress;

    progress.stage = (InstallStage)installer->stage.load();
    progress.received = net::received(installer->session);
    progress.total = installer->total;

    return progress;
}

bool poll_install(Installer* installer, InstallResult* result) {
    const bool finished = installer->running && installer->done;

    if (!finished) {
        return false;
    }

    installer->thread.join();
    installer->running = false;
    installer->stage = INSTALL_IDLE;

    *result = std::move(installer->result);

    return true;
}

bool relaunch(const fs::path& executable) {
#if defined(_WIN32)
    std::wstring command = L"\"" + executable.wstring() + L"\"";

    STARTUPINFOW startup = {};
    PROCESS_INFORMATION process = {};

    startup.cb = sizeof(startup);

    const BOOL ok = CreateProcessW(
        executable.c_str(), command.data(),
        nullptr, nullptr, FALSE, 0, nullptr,
        nullptr, &startup, &process
    );

    if (!ok) {
        return false;
    }

    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);

    return true;
#else
    std::string path = executable.string();
    char* argv[] = { path.data(), nullptr };

    pid_t pid = 0;

    return posix_spawn(&pid, path.c_str(), nullptr, nullptr, argv, environ) == 0;
#endif
}

}
