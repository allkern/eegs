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
#include <vector>
#include <string>
#include <cctype>
#include <cstring>

#include "iris.hpp"

#include "portable-file-dialogs.h"
#include "res/IconsMaterialSymbols.h"
#include "imgui_internal.h"

#include "ee/vu_dis.hpp"
#include "ee/vu_def.hpp"
#include "ps2.hpp"

#include <algorithm> 
#include <cctype>
#include <locale>

// Trim from the start (in place)
inline void ltrim_impl(std::string &s) {
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), [](unsigned char ch) {
        return !std::isspace(ch);
    }));
}

// Trim from the end (in place)
inline void rtrim_impl(std::string &s) {
    s.erase(std::find_if(s.rbegin(), s.rend(), [](unsigned char ch) {
        return !std::isspace(ch);
    }).base(), s.end());
}

// Trim from both ends (in place)
inline void trim_impl(std::string &s) {
    rtrim_impl(s);
    ltrim_impl(s);
}

// Trim from the start (copying)
inline std::string ltrim(std::string s) {
    ltrim_impl(s);
    return s;
}

// Trim from the end (copying)
inline std::string rtrim(std::string s) {
    rtrim_impl(s);
    return s;
}

// Trim from both ends (copying)
inline std::string trim(std::string s) {
    trim_impl(s);
    return s;
}

#define IM_RGB(r, g, b) ImVec4(((float)r / 255.0f), ((float)g / 255.0f), ((float)b / 255.0f), 1.0)

namespace iris {

static vu::dis::Dis g_vu_dis_state = { 0 };

static uint32_t addr = 0;
static bool stop_at_e_bit = false;
static bool disassemble_all = false;
static bool add_padding = true;
static bool compact_view = false;
static bool show_address_opcode = true;

void print_highlighted_vu1(Instance* iris, const char* buf) {
    using namespace ImGui;

    std::vector <std::string> tokens;

    std::string text;

    while (*buf) {
        text.clear();        

        if (isalpha(*buf)) {
            while (isalpha(*buf) || isdigit(*buf) || (*buf == '.'))
                text.push_back(*buf++);
        } else if (isxdigit(*buf) || (*buf == '-')) {
            while (isxdigit(*buf) || (*buf == 'x') || (*buf == '-') || (*buf == '.'))
                text.push_back(*buf++);
        } else if (*buf == '$') {
            while (*buf == '$' || isdigit(*buf) || isalpha(*buf) || *buf == '_')
                text.push_back(*buf++);
        } else if (*buf == ',') {
            while (*buf == ',')
                text.push_back(*buf++);
        } else if (*buf == '(') {
            while (*buf == '(')
                text.push_back(*buf++);
        } else if (*buf == ')') {
            while (*buf == ')')
                text.push_back(*buf++);
        } else if (*buf == '<') {
            while (*buf != '>')
                text.push_back(*buf++);

            text.push_back(*buf++);
        } else if (*buf == '_') {
            text.push_back(*buf++);
        } else if (*buf == '.') {
            text.push_back(*buf++);
        } else if (*buf == '+') {
            text.push_back(*buf++);
        } else if (*buf == '-') {
            text.push_back(*buf++);
        } else {
            iris_warning(&iris->log.ui, "Unhandled char {} ({}) \"{}\"", *buf, (int)*buf, buf);

            exit(1);
        }

        while (isspace(*buf))
            text.push_back(*buf++);

        tokens.push_back(text);
    }

    for (const std::string& t : tokens) {
        ImVec4 col = ImVec4(
            iris->ui.codeview_color_register.Value.x,
            iris->ui.codeview_color_register.Value.y,
            iris->ui.codeview_color_register.Value.z,
            iris->ui.codeview_color_register.Value.w
        );

        if (t[0] == 'v' && (t[1] == 'f' || t[1] == 'i')) {
            TextColored(col, "%s", t.c_str());
        } else if (rtrim(t) == "acc") {
            TextColored(col, "%s", t.c_str());
        } else if (rtrim(t) == "q") {
            TextColored(col, "%s", t.c_str());
        } else if (rtrim(t) == "p") {
            TextColored(col, "%s", t.c_str());
        } else if (rtrim(t) == "i") {
            TextColored(col, "%s", t.c_str());
        } else if (rtrim(t) == "r") {
            TextColored(col, "%s", t.c_str());
        } else if (isalpha(t[0])) {
            col = ImVec4(
                iris->ui.codeview_color_mnemonic.Value.x,
                iris->ui.codeview_color_mnemonic.Value.y,
                iris->ui.codeview_color_mnemonic.Value.z,
                iris->ui.codeview_color_mnemonic.Value.w
            );

            TextColored(col, "%s", t.c_str());
        } else if (isdigit(t[0]) || t[0] == '-') {
            col = ImVec4(
                iris->ui.codeview_color_number.Value.x,
                iris->ui.codeview_color_number.Value.y,
                iris->ui.codeview_color_number.Value.z,
                iris->ui.codeview_color_number.Value.w
            );

            TextColored(col, "%s", t.c_str());
        } else if (t[0] == '<') {
            col = ImVec4(
                iris->ui.codeview_color_other.Value.x,
                iris->ui.codeview_color_other.Value.y,
                iris->ui.codeview_color_other.Value.z,
                iris->ui.codeview_color_other.Value.w
            );

            TextColored(col, "%s", t.c_str());
        } else {
            Text("%s", t.c_str());
        }

        SameLine(0.0f, 0.0f);
    }

    NewLine();
}

static void pad_right(char* buf, size_t size, size_t width) {
    size_t length = strlen(buf);

    while ((length < width) && ((length + 1) < size)) {
        buf[length] = ' ';
        length++;
    }

    buf[length] = '\0';
}

static void show_vu_disassembly_view(Instance* iris, uint64_t* mem, size_t size) {
    using namespace ImGui;

    float font_scale = GetStyle().FontScaleMain;

    GetStyle().FontScaleMain = iris->ui.codeview_font_scale;

    PushFont(iris->ui.font_code);

    if (!iris->ui.codeview_use_theme_background) {
        PushStyleColor(ImGuiCol_TableRowBg, ImVec4(
            iris->ui.codeview_color_background.Value.x,
            iris->ui.codeview_color_background.Value.y,
            iris->ui.codeview_color_background.Value.z,
            iris->ui.codeview_color_background.Value.w
        ));
        PushStyleColor(ImGuiCol_TableRowBgAlt, ImVec4(
            iris->ui.codeview_color_background.Value.x,
            iris->ui.codeview_color_background.Value.y,
            iris->ui.codeview_color_background.Value.z,
            iris->ui.codeview_color_background.Value.w
        ));
        PushStyleColor(ImGuiCol_Text, ImVec4(
            iris->ui.codeview_color_text.Value.x,
            iris->ui.codeview_color_text.Value.y,
            iris->ui.codeview_color_text.Value.z,
            iris->ui.codeview_color_text.Value.w
        ));
        PushStyleColor(ImGuiCol_TextDisabled, ImVec4(
            iris->ui.codeview_color_comment.Value.x,
            iris->ui.codeview_color_comment.Value.y,
            iris->ui.codeview_color_comment.Value.z,
            iris->ui.codeview_color_comment.Value.w
        ));
    }

    if (BeginTable("table1", compact_view ? 2 : 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_Hideable)) {
        PushFont(iris->ui.font_small_code);

        TableSetupColumn(" Address/Opcode");
        TableSetupColumn(compact_view ? "Upper/Lower" : "Upper");

        if (!compact_view) {
            TableSetupColumn("Lower");
        }

        TableHeadersRow();
        PopFont();

        int e_bit = 0;

        for (int row = disassemble_all ? 0 : addr; row < size; row++) {
            g_vu_dis_state.addr = row * 8;

            TableNextRow();
            TableSetColumnIndex(0);

            uint64_t u = mem[row] >> 32;
            uint64_t l = mem[row] & 0xffffffff;

            if (!compact_view) {
                TextDisabled("%04x: %08x %08x", (uint32_t)row, (uint32_t)u, (uint32_t)l); SameLine();
            } else {
                TextDisabled("%04x: %08x", (uint32_t)row, (uint32_t)u); SameLine();
            }

            TableSetColumnIndex(1);

            char upper[512], lower[512];

            g_vu_dis_state.addr = row;

            vu::dis::disassemble_upper(upper, sizeof(upper), u, &g_vu_dis_state);
            vu::dis::disassemble_lower(lower, sizeof(lower), l, &g_vu_dis_state, u & 0x80000000);

            if (add_padding && !compact_view) {
                pad_right(upper, sizeof(upper), 40);
                pad_right(lower, sizeof(lower), 40);
            }

            print_highlighted_vu1(iris, upper);

            if (!compact_view) {
                TableSetColumnIndex(2);
            }

            print_highlighted_vu1(iris, lower);

            if (e_bit && stop_at_e_bit && !disassemble_all) break;

            e_bit = (u & 0x40000000) ? 1 : 0;
        }

        EndTable();
    }

    PopFont();

    if (!iris->ui.codeview_use_theme_background) {
        PopStyleColor(4);
    }

    GetStyle().FontScaleMain = font_scale;
}

static void write_disassembly_row(FILE* file, uint64_t* mem, int row) {
    uint64_t u = mem[row] >> 32;
    uint64_t l = mem[row] & 0xffffffff;

    char upper[512], lower[512];

    g_vu_dis_state.addr = row;

    vu::dis::disassemble_upper(upper, sizeof(upper), u, &g_vu_dis_state);
    vu::dis::disassemble_lower(lower, sizeof(lower), l, &g_vu_dis_state, u & 0x80000000);

    if (add_padding && !compact_view) {
        pad_right(upper, sizeof(upper), 40);
        pad_right(lower, sizeof(lower), 40);
    }

    if (compact_view) {
        fprintf(file, "%04x: %08x %s\n", (uint32_t)row, (uint32_t)u, upper);
        fprintf(file, "      %08x %s\n", (uint32_t)l, lower);
    } else {
        fprintf(file, "%04x: %08x %08x %s %s\n", (uint32_t)row, (uint32_t)u, (uint32_t)l, upper, lower);
    }
}

void save_disassembly(FILE* file, uint64_t* mem, size_t size) {
    int e_bit = 0;

    for (int row = disassemble_all ? 0 : addr; row < (int)size; row++) {
        write_disassembly_row(file, mem, row);

        if (e_bit && stop_at_e_bit && !disassemble_all) break;

        e_bit = ((mem[row] >> 32) & 0x40000000) ? 1 : 0;
    }
}

static int find_program_end(uint64_t* mem, size_t size, int start) {
    for (int row = start; row < (int)size; row++) {
        if (!((mem[row] >> 32) & 0x40000000)) {
            continue;
        }

        int end = row + 2;

        return end < (int)size ? end : (int)size;
    }

    return -1;
}

static bool range_has_code(uint64_t* mem, int start, int end) {
    for (int row = start; row < end; row++) {
        if (mem[row]) {
            return true;
        }
    }

    return false;
}

void save_all_programs(FILE* file, uint64_t* mem, size_t size) {
    int start = 0;
    int count = 0;

    while (start < (int)size) {
        int end = find_program_end(mem, size, start);

        if (end < 0) {
            break;
        }

        fprintf(file, "%s; program %d, %04x-%04x\n", count ? "\n" : "", count, start, end - 1);

        for (int row = start; row < end; row++) {
            write_disassembly_row(file, mem, row);
        }

        start = end;
        count++;
    }

    if (start < (int)size && range_has_code(mem, start, (int)size)) {
        fprintf(file, "%s; trailing code, %04x-%04x\n", count ? "\n" : "", start, (int)size - 1);

        for (int row = start; row < (int)size; row++) {
            write_disassembly_row(file, mem, row);
        }
    }
}

bool VuDisassembler::begin() {
    ImGui::PushFont(iris->ui.font_icons);

    return Applet::begin();
}

void VuDisassembler::end() {
    ImGui::End();
    ImGui::PopFont();
}

void VuDisassembler::on_render() {
    using namespace ImGui;

    static const char* const vu_names[] = { "VU0", "VU1" };
    static int vu_index = 0;

    if (BeginMenuBar()) {
        if (imgui::BeginMenu("File")) {
            if (imgui::MenuItem(ICON_MS_FILE_SAVE " Save disassembly as...", NULL)) {
                
            }

            ImGui::EndMenu();
        }

        if (imgui::BeginMenu("Settings")) {
            imgui::MenuItem(ICON_MS_FORMAT_LETTER_SPACING_WIDER " Add padding", NULL, &add_padding);
            imgui::MenuItem(ICON_MS_COLLAPSE_ALL " Compact view", NULL, &compact_view);

            ImGui::EndMenu();
        }

        EndMenuBar();
    }

    imgui::segmented("##vudis_vu", &vu_index, vu_names, 2, 56.0f);

    SameLine();
    SeparatorEx(ImGuiSeparatorFlags_Vertical);
    SameLine();

    vu::Vu* vu = vu_index ? iris->ps2->vu1 : iris->ps2->vu0;
    uint64_t* mem = vu::get_micro_mem_ptr(vu, 0);
    int size = vu_index ? 2048 : 512;

    BeginDisabled(disassemble_all);
    AlignTextToFramePadding();
    Text("Address"); SameLine();

    SetNextItemWidth(100.0f);
    PushFont(iris->ui.font_code);

    InputInt("##address", (int*)&addr, 0, 0, ImGuiInputTextFlags_CharsHexadecimal | ImGuiInputTextFlags_EscapeClearsAll);

    PopFont();

    SameLine();
    Checkbox("Stop at E bit", &stop_at_e_bit);

    EndDisabled();

    SameLine();
    Checkbox("Disassemble all", &disassemble_all); SameLine();
    if (Button(ICON_MS_SAVE)) {
        std::string title = std::string("Save ") + vu_names[vu_index] + " disassembly";
        std::string name = vu_index ? "vu1.s" : "vu0.s";

        pfd::save_file file(title, name, { "Text files", "*.txt" });

        if (!file.result().empty()) {
            FILE* f = fopen(file.result().c_str(), "w");

            if (f) {
                save_disassembly(f, mem, size);

                fclose(f);
            } else {
                pfd::message("Error", "Failed to open file for writing.", pfd::choice::ok, pfd::icon::error);
            }
        }
    }
    SetItemTooltip("Save what the disassembly below is showing");
    SameLine();

    if (Button(ICON_MS_SAVE_AS)) {
        std::string title = std::string("Save all ") + vu_names[vu_index] + " programs";
        std::string name = vu_index ? "vu1_programs.s" : "vu0_programs.s";

        pfd::save_file file(title, name, { "Text files", "*.txt" });

        if (!file.result().empty()) {
            FILE* f = fopen(file.result().c_str(), "w");

            if (f) {
                save_all_programs(f, mem, size);

                fclose(f);
            } else {
                pfd::message("Error", "Failed to open file for writing.", pfd::choice::ok, pfd::icon::error);
            }
        }
    }
    SetItemTooltip("Save all programs in micro memory");
    SameLine();

    BeginDisabled(!stop_at_e_bit);
    if (Button(ICON_MS_ARROW_RIGHT_ALT " Next program")) {
        int prev = addr;

        addr = 0;

        for (int i = prev; i < size; i++) {
            uint32_t upper = mem[i] >> 32;

            if (upper & 0x40000000) {
                addr = i + 2;

                break;
            }
        }
    }
    EndDisabled();

    imgui::section(iris, "Disassembly");

    if (BeginChild(vu_index ? "vu1##disassembly" : "vu0##disassembly")) {
        show_vu_disassembly_view(iris, mem, size);
    } EndChild();
}

}
