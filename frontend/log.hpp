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
#include <string>

#include "imgui.h"

#include "logger.hpp"

namespace iris {

constexpr size_t LOG_HISTORY_MAX = 8192;

struct LogSource {
    logger::Logger* logger = nullptr;
    size_t logger_id = 0;
};

struct LogEntry {
    logger::Timestamp time;
    logger::Level level;
    size_t source;
    std::string text;
};

const char* log_level_name(logger::Level level);
const char* log_level_ansi(logger::Level level);
ImVec4 log_level_color(logger::Level level);
logger::Level log_level_from_name(const std::string& name);
std::string log_format_time(logger::Timestamp time);

struct Instance;

void log_apply_settings(Instance* iris);
void log_close_file(Instance* iris);
void log_write_file(Instance* iris, const LogEntry& entry);

}
