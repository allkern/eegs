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
#include "menu.hpp"

namespace iris::menu {

#ifdef __APPLE__
inline constexpr bool NATIVE = true;
#else
inline constexpr bool NATIVE = false;
#endif

static std::vector <Node> g_nodes;
static std::vector <Node> g_published;
static std::vector <int> g_pending;

static int g_depth = 0;
static bool g_popup = false;

static bool use_imgui() {
    return !NATIVE || g_popup;
}

bool native() {
    return !use_imgui();
}

void activate(int index) {
    g_pending.push_back(index);
}

static bool take(int index) {
    for (size_t i = 0; i < g_pending.size(); i++) {
        if (g_pending[i] != index)
            continue;

        g_pending.erase(g_pending.begin() + i);

        return true;
    }

    return false;
}

bool begin_bar(Instance* iris) {
    if (!NATIVE) {
        if (iris->fullscreen || iris->no_decorations)
            return false;

        ImGui::PushFont(iris->ui.font_icons);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0, 7.0));

        if (ImGui::BeginMainMenuBar())
            return true;

        ImGui::PopStyleVar();
        ImGui::PopFont();

        return false;
    }

    g_nodes.clear();

    g_depth = 0;

    return true;
}

void end_bar(Instance* iris) {
    if (!NATIVE) {
        ImGui::EndMainMenuBar();
        ImGui::PopStyleVar();
        ImGui::PopFont();

        return;
    }

    if (g_nodes != g_published) {
        g_published = g_nodes;

        platform::set_menubar(iris, g_published);
    }

    g_pending.clear();
}

bool begin_popup(Instance* iris, const char* id) {
    ImGui::PushFont(iris->ui.font_icons);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0, 7.0));

    if (ImGui::BeginPopup(id)) {
        g_popup = true;

        return true;
    }

    ImGui::PopStyleVar();
    ImGui::PopFont();

    return false;
}

void end_popup() {
    g_popup = false;

    ImGui::EndPopup();
    ImGui::PopStyleVar();
    ImGui::PopFont();
}

bool begin(const char* label, bool enabled) {
    if (use_imgui())
        return imgui::BeginMenu(label, enabled);

    Node node;

    node.label = label;
    node.depth = g_depth;
    node.submenu = true;
    node.enabled = enabled;

    g_nodes.push_back(node);

    g_depth++;

    // Unlike ImGui the body always runs, because a retained menu has to be
    // described whether or not it happens to be open
    return true;
}

void end() {
    if (use_imgui()) {
        ImGui::EndMenu();

        return;
    }

    g_depth--;
}

bool item(const char* label, const char* shortcut, bool selected, bool enabled) {
    if (use_imgui())
        return imgui::MenuItem(label, shortcut, selected, enabled);

    Node node;

    node.label = label;
    node.shortcut = shortcut ? shortcut : "";
    node.depth = g_depth;
    node.enabled = enabled;
    node.checked = selected;

    int index = (int)g_nodes.size();

    g_nodes.push_back(node);

    return take(index);
}

bool item(const char* label, const char* shortcut, bool* selected, bool enabled) {
    if (use_imgui())
        return imgui::MenuItem(label, shortcut, selected, enabled);

    bool clicked = item(label, shortcut, selected && *selected, enabled);

    if (clicked && selected)
        *selected = !*selected;

    return clicked;
}

void separator() {
    if (use_imgui()) {
        ImGui::Separator();

        return;
    }

    Node node;

    node.depth = g_depth;
    node.separator = true;

    g_nodes.push_back(node);
}

}
