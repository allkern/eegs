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
#include <memory>
#include <string>
#include <vector>

namespace iris::memfs {

struct Node {
    std::string name;
    bool directory = false;
    bool writable = false;
    std::vector <uint8_t> data;
    std::vector <std::shared_ptr <Node>> children;
    Node* parent = nullptr;
};

using NodePtr = std::shared_ptr <Node>;

struct Fs {
    NodePtr root;
};

Fs* create();
void destroy(Fs* fs);
NodePtr add_dir(Node* parent, const std::string& name, bool writable);
NodePtr add_file(Node* parent, const std::string& name, std::vector <uint8_t> data, bool writable);
NodePtr lookup(Fs* fs, const std::string& path);
NodePtr create_file(Fs* fs, const std::string& path);
NodePtr make_dir(Fs* fs, const std::string& path);
bool remove(Fs* fs, const std::string& path);
bool rename(Fs* fs, const std::string& from, const std::string& to);
size_t count_files(const Node* node);
size_t total_size(const Node* node);
bool dump(Fs* fs, const std::string& dir);

}
