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
#include <filesystem>
#include <fstream>

#include "memfs.hpp"

namespace iris::memfs {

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

static std::vector <std::string> split(const std::string& path) {
    std::vector <std::string> parts;

    size_t first = path.find_first_not_of(" \t\r\n");
    size_t last = path.find_last_not_of(" \t\r\n");

    if (first == std::string::npos) {
        return parts;
    }

    std::string trimmed = path.substr(first, last - first + 1);

    std::string part;

    auto flush = [&]() {
        if (part.empty() || part == ".") {
            part.clear();

            return;
        }

        if (part == "..") {
            if (parts.size()) {
                parts.pop_back();
            }
        } else if (!(part == "~" && parts.empty())) {
            parts.push_back(part);
        }

        part.clear();
    };

    for (char c : trimmed) {
        if (c == '/' || c == '\\') {
            flush();
        } else {
            part += c;
        }
    }

    flush();

    return parts;
}

static NodePtr find_child(const Node* node, const std::string& name) {
    for (const NodePtr& child : node->children) {
        if (equals_nocase(child->name, name)) {
            return child;
        }
    }

    return nullptr;
}

static NodePtr search(Fs* fs, const std::vector <std::string>& parts, size_t count) {
    NodePtr node = fs->root;

    for (size_t i = 0; i < count && node; i++) {
        if (!node->directory) {
            return nullptr;
        }

        node = find_child(node.get(), parts[i]);
    }

    return node;
}

Fs* create() {
    Fs* fs = new Fs();

    fs->root = std::make_shared <Node>();
    fs->root->directory = true;

    return fs;
}

void destroy(Fs* fs) {
    delete fs;
}

NodePtr add_dir(Node* parent, const std::string& name, bool writable) {
    NodePtr existing = find_child(parent, name);

    if (existing) {
        return existing->directory ? existing : nullptr;
    }

    NodePtr node = std::make_shared <Node>();

    node->name = name;
    node->directory = true;
    node->writable = writable;
    node->parent = parent;

    parent->children.push_back(node);

    return node;
}

NodePtr add_file(Node* parent, const std::string& name, std::vector <uint8_t> data, bool writable) {
    NodePtr node = find_child(parent, name);

    if (node && node->directory) {
        return nullptr;
    }

    if (!node) {
        node = std::make_shared <Node>();

        node->name = name;
        node->parent = parent;

        parent->children.push_back(node);
    }

    node->writable = writable;
    node->data = std::move(data);

    return node;
}

NodePtr lookup(Fs* fs, const std::string& path) {
    std::vector <std::string> parts = split(path);

    return search(fs, parts, parts.size());
}

NodePtr create_file(Fs* fs, const std::string& path) {
    std::vector <std::string> parts = split(path);

    if (parts.empty()) {
        return nullptr;
    }

    NodePtr existing = search(fs, parts, parts.size());

    if (existing) {
        return existing->directory ? nullptr : existing;
    }

    NodePtr parent = search(fs, parts, parts.size() - 1);

    if (!parent || !parent->directory || !parent->writable) {
        return nullptr;
    }

    return add_file(parent.get(), parts.back(), {}, true);
}

NodePtr make_dir(Fs* fs, const std::string& path) {
    std::vector <std::string> parts = split(path);

    if (parts.empty() || search(fs, parts, parts.size())) {
        return nullptr;
    }

    NodePtr parent = search(fs, parts, parts.size() - 1);

    if (!parent || !parent->directory || !parent->writable) {
        return nullptr;
    }

    return add_dir(parent.get(), parts.back(), true);
}

static bool detach(const NodePtr& node) {
    Node* parent = node->parent;

    if (!parent || !parent->writable || !node->writable) {
        return false;
    }

    auto it = std::find(parent->children.begin(), parent->children.end(), node);

    if (it == parent->children.end()) {
        return false;
    }

    parent->children.erase(it);

    node->parent = nullptr;

    return true;
}

bool remove(Fs* fs, const std::string& path) {
    NodePtr node = lookup(fs, path);

    if (!node || (node->directory && node->children.size())) {
        return false;
    }

    return detach(node);
}

bool rename(Fs* fs, const std::string& from, const std::string& to) {
    NodePtr node = lookup(fs, from);

    std::vector <std::string> parts = split(to);

    if (!node || parts.empty() || search(fs, parts, parts.size())) {
        return false;
    }

    NodePtr parent = search(fs, parts, parts.size() - 1);

    if (!parent || !parent->directory || !parent->writable) {
        return false;
    }

    if (!detach(node)) {
        return false;
    }

    node->name = parts.back();
    node->parent = parent.get();

    parent->children.push_back(node);

    return true;
}

size_t count_files(const Node* node) {
    if (!node->directory) {
        return 1;
    }

    size_t count = 0;

    for (const NodePtr& child : node->children) {
        count += count_files(child.get());
    }

    return count;
}

size_t total_size(const Node* node) {
    size_t size = node->data.size();

    for (const NodePtr& child : node->children) {
        size += total_size(child.get());
    }

    return size;
}

static bool dump_node(const Node* node, const std::filesystem::path& path) {
    std::error_code ec;

    if (!node->directory) {
        std::ofstream file(path, std::ios::binary | std::ios::trunc);

        file.write((const char*)node->data.data(), (std::streamsize)node->data.size());

        return file.good();
    }

    std::filesystem::create_directories(path, ec);

    for (const NodePtr& child : node->children) {
        if (!dump_node(child.get(), path / child->name)) {
            return false;
        }
    }

    return true;
}

bool dump(Fs* fs, const std::string& dir) {
    return dump_node(fs->root.get(), std::filesystem::path(dir));
}

}
