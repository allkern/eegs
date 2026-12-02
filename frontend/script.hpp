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
#include <string>

#include <SDL3/SDL.h>

namespace iris {

struct Instance;

namespace script {

struct Script;

enum State {
    STATE_IDLE,
    STATE_RUNNING,
    STATE_DONE,
    STATE_FAILED
};

bool load(Instance* iris, const std::string& path);
bool load_source(Instance* iris, const std::string& source, const std::string& name);
void unload(Instance* iris);
bool is_loaded(Instance* iris);
State get_state(Instance* iris);
std::string get_name(Instance* iris);
std::string get_error(Instance* iris);
uint64_t get_frame(Instance* iris);
void frame(Instance* iris);
int get_exec_hooks(Instance* iris, uint32_t* addrs, int max);
void exec_hook(Instance* iris, uint32_t pc);
SDL_AppResult flush(Instance* iris);

}

}
