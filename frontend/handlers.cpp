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

#include "iris.hpp"

#ifdef _WIN32
#include <io.h>
#define iris_isatty _isatty
#define iris_fileno _fileno
#else
#include <unistd.h>
#define iris_isatty isatty
#define iris_fileno fileno
#endif

namespace iris {

static bool console_is_tty() {
    static const bool tty = iris_isatty(iris_fileno(stdout)) != 0;

    return tty;
}

void handle_ee_tty_event(void* udata, char c) {
    Instance* iris = (Instance*)udata;

    if (c == '\r')
        return;

    if (c == '\n') {
        if (iris->debug.ee_log.back().size())
            iris_info(&iris->log.ee_tty, "{}", iris->debug.ee_log.back().c_str());

        iris->debug.ee_log.push_back("");
    } else {
        iris->debug.ee_log.back().push_back(c);
    }
}

void handle_iop_tty_event(void* udata, char c) {
    Instance* iris = (Instance*)udata;

    if (c == '\r')
        return;

    if (c == '\n') {
        if (iris->debug.iop_log.back().size())
            iris_info(&iris->log.iop_tty, "{}", iris->debug.iop_log.back().c_str());

        iris->debug.iop_log.push_back("");
    } else {
        iris->debug.iop_log.back().push_back(c);
    }
}

void handle_log_event(void* udata, logger::Timestamp time, logger::Level level, const logger::Source& source, const std::string& text) {
    Instance* iris = (Instance*)udata;

    {
        std::lock_guard <std::mutex> lock(iris->log_mutex);

        iris->log_history.push_back({ time, level, source.id, text });

        while (iris->log_history.size() > LOG_HISTORY_MAX)
            iris->log_history.pop_front();

        if (iris->log_to_file && iris->log_file) {
            log_write_file(iris, iris->log_history.back());

            fflush(iris->log_file);
        }
    }

    if (iris->log_to_console) {
        FILE* stream = level >= logger::LEVEL_WARNING ? stderr : stdout;

        std::string stamp = log_format_time(time);

        if (console_is_tty()) {
            fmt::print(stream, "\x1b[38;5;244m{}\x1b[0m {}{:<5}\x1b[0m \x1b[38;5;244m{:>8}\x1b[0m  {}\n",
                stamp, log_level_ansi(level), log_level_name(level), source.name, text);
        } else {
            fmt::print(stream, "{} {:<5} {:>8}  {}\n", stamp, log_level_name(level), source.name, text);
        }

        fflush(stream);
    }

    if (level != logger::LEVEL_FATAL_ERROR)
        return;

    if (iris->fatal_error)
        return;

    iris->fatal_error = true;
    iris->fatal_error_text = fmt::format("{}: {}", source.name, text);

    iris->debug.pause = true;
}

void init_logger(Instance* iris) {
    platform::init_console();

    iris->logger = logger::create();

    logger::register_callback(iris->logger, handle_log_event, iris);

    auto reg = [iris](LogSource& src, const std::string& name) {
        src.logger = iris->logger;
        src.logger_id = logger::register_source(iris->logger, name);

        iris->frontend_log_sources.push_back(src.logger_id);
    };

    reg(iris->log.iris, "iris");
    reg(iris->log.vulkan, "vulkan");
    reg(iris->log.render, "render");
    reg(iris->log.shaders, "shaders");
    reg(iris->log.imgui, "imgui");
    reg(iris->log.elf, "elf");
    reg(iris->log.settings, "settings");
    reg(iris->log.emu, "emu");
    reg(iris->log.ee_tty, "ee_tty");
    reg(iris->log.iop_tty, "iop_tty");
    reg(iris->log.sysmem_tty, "sysmem_tty");
    reg(iris->log.input, "input");
    reg(iris->log.audio, "audio");
    reg(iris->log.slirp, "slirp");
    reg(iris->log.net, "net");
    reg(iris->log.library, "library");
    reg(iris->log.platform, "platform");
    reg(iris->log.wega, "wega");
    reg(iris->log.ui, "ui");
    reg(iris->log.script, "script");
    reg(iris->log.updater, "updater");
}

void handle_sysmem_tty_event(void* udata, char c) {
    Instance* iris = (Instance*)udata;

    if (c == '\r')
        return;

    if (c == '\n') {
        if (iris->debug.sysmem_log.back().size())
            iris_info(&iris->log.sysmem_tty, "{}", iris->debug.sysmem_log.back().c_str());

        iris->debug.sysmem_log.push_back("");
    } else {
        iris->debug.sysmem_log.back().push_back(c);
    }
}

}