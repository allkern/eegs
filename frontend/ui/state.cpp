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

#include <vector>
#include <string>
#include <cctype>

#include "iris.hpp"

#include "res/IconsMaterialSymbols.h"

#include "ee/ee_dis.hpp"
#include "ee/ee_def.hpp"
#include "ee/vu_def.hpp"
#include "iop/iop_def.hpp"
#include "iop/iop_dis.hpp"
#include "ps2.hpp"

#define IM_RGB(r, g, b) ImVec4(((float)r / 255.0f), ((float)g / 255.0f), ((float)b / 255.0f), 1.0)

namespace iris {

static ImVec4 changed_color(float a) {
    const ImVec4& text = ImGui::GetStyleColorVec4(ImGuiCol_Text);
    const ImVec4 hi(0.98f, 0.36f, 0.42f, text.w);

    return ImVec4(
        text.x + (hi.x - text.x) * a,
        text.y + (hi.y - text.y) * a,
        text.z + (hi.z - text.z) * a,
        text.w
    );
}

static const char* ee_cop0_r[] = {
    "Index",
    "Random",
    "EntryLo0",
    "EntryLo1",
    "Context",
    "PageMask",
    "Wired",
    "Unused7",
    "BadVAddr",
    "Count",
    "EntryHi",
    "Compare",
    "Status",
    "Cause",
    "EPC",
    "PRId",
    "Config",
    "Unused17",
    "Unused18",
    "Unused19",
    "Unused20",
    "Unused21",
    "Unused22",
    "BadPAddr",
    "Debug",
    "Perf",
    "Unused26",
    "Unused27",
    "TagLo",
    "TagHi",
    "ErrorEPC",
    "Unused31"
};

static const char* mips_cc_r[] = {
    "r0", "at", "v0", "v1", "a0", "a1", "a2", "a3",
    "t0", "t1", "t2", "t3", "t4", "t5", "t6", "t7",
    "s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7",
    "t8", "t9", "k0", "k1", "gp", "sp", "fp", "ra"
};

static const char* vu0i_regs[] = {
    "vi00",
    "vi01",
    "vi02",
    "vi03",
    "vi04",
    "vi05",
    "vi06",
    "vi07",
    "vi08",
    "vi09",
    "vi10",
    "vi11",
    "vi12",
    "vi13",
    "vi14",
    "vi15",
    "Status",
    "MAC",
    "Clip",
    "Reserved",
    "R",
    "I",
    "Q",
    "Reserved",
    "Reserved",
    "Reserved",
    "TPC",
    "CMSAR0",
    "FBRST",
    "VPUSTAT",
    "Reserved",
    "CMSAR1"
};

static uint128_t ee_prev[32];
static uint128_t ee_frames[32];
static uint32_t ee_cop0_prev[32];
static uint32_t ee_cop0_frames[32];
static uint32_t vu0i_prev[32];
static uint32_t vu0i_frames[32];
static uint32_t ee_fpu_prev[32];
static uint32_t ee_fpu_frames[32];
static vu::Reg128 vu0f_prev[32];
static uint128_t vu0f_frames[32];
static uint32_t iop_prev[32];
static uint32_t iop_frames[32];

static bool vu0f_float;

static ImGuiTableFlags ee_table_sizing = ImGuiTableFlags_SizingStretchSame;
static ImGuiTableFlags iop_table_sizing = ImGuiTableFlags_SizingStretchProp;

static inline void show_ee_main_registers(Instance* iris) {
    using namespace ImGui;

    ee::Ee* ee = iris->ps2->ee;

    for (int i = 0; i < 32; i++) {
        for (int j = 0; j < 4; j++) {
            if (ee_prev[i].u32[j] != ee->r[i].u32[j])
                ee_frames[i].u32[j] = 60;
        }

        ee_prev[i] = ee->r[i];
    }

    PushFont(iris->ui.font_code);

    if (BeginTable("ee#registers", 5, ImGuiTableFlags_RowBg | ee_table_sizing)) {
        PushFont(iris->ui.font_small_code);
        TableSetupColumn("Reg");
        TableSetupColumn("96-127");
        TableSetupColumn("64-95");
        TableSetupColumn("32-63");
        TableSetupColumn("0-31");
        TableHeadersRow();
        PopFont();

        for (int i = 0; i < 32; i++) {
            TableNextRow();

            TableSetColumnIndex(0);

            Text("%s", mips_cc_r[i]);

            for (int j = 0; j < 4; j++) {
                float a = (float)ee_frames[i].u32[j] / 60.0f;

                TableSetColumnIndex(1+(3-j));

                char label[5]; snprintf(label, 5, "##%02x", (i << 2) | j);

                if (Selectable(label, false, ImGuiSelectableFlags_AllowOverlap)) {
                    OpenPopup("Change register value");
                } SameLine(0.0, 0.0);

                if (BeginPopupContextItem(NULL, ImGuiPopupFlags_MouseButtonLeft)) {
                    static char new_value[9];

                    PushFont(iris->ui.font_small_code);
                    TextDisabled("Edit "); SameLine(0.0, 0.0);
                    Text("%s", mips_cc_r[i]); SameLine(0.0, 0.0);
                    TextDisabled(" (bits %d-%d)", j*32, ((j+1)*32)-1);
                    PopFont();

                    PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0, 2.0));
                    PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0, 8.0));

                    PushFont(iris->ui.font_body);
                    PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.35, 0.35, 0.35, 0.35));

                    AlignTextToFramePadding();
                    Text(ICON_MS_EDIT); SameLine();

                    SetNextItemWidth(100);
                    PushFont(iris->ui.font_code);

                    if (InputText("##", new_value, 9, ImGuiInputTextFlags_CharsHexadecimal | ImGuiInputTextFlags_EnterReturnsTrue)) {
                        if (new_value[0])
                            ee->r[i].u32[j] = strtoul(new_value, NULL, 16);

                        CloseCurrentPopup();
                    }

                    PopFont();

                    if (Button("Change")) {
                        if (new_value[0])
                            ee->r[i].u32[j] = strtoul(new_value, NULL, 16);

                        CloseCurrentPopup();
                    } SameLine();

                    if (Button("Cancel"))
                        CloseCurrentPopup();

                    PopStyleColor();
                    PopStyleVar(2);

                    PopFont();
                    EndPopup();
                }

                TextColored(changed_color(a), "%08x", ee->r[i].u32[j]);
            }
        }
    }

    EndTable();

    PopFont();
}

static inline void show_ee_cop0_registers(Instance* iris) {
    using namespace ImGui;

    ee::Ee* ee = iris->ps2->ee;

    for (int i = 0; i < 32; i++) {
        if (ee_cop0_prev[i] != ee->cop0_r[i])
            ee_cop0_frames[i] = 60;

        ee_cop0_prev[i] = ee->cop0_r[i];
    }

    PushFont(iris->ui.font_code);

    if (BeginTable("ee#cop0registers", 5, ImGuiTableFlags_RowBg | ee_table_sizing)) {
        PushFont(iris->ui.font_small_code);
        TableSetupColumn("Reg");
        TableSetupColumn("96-127");
        TableSetupColumn("64-95");
        TableSetupColumn("32-63");
        TableSetupColumn("0-31");
        TableHeadersRow();
        PopFont();

        for (int i = 0; i < 32; i++) {
            float a = (float)ee_cop0_frames[i] / 60.0f;

            TableNextRow();

            TableSetColumnIndex(0);

            Text("%s", ee_cop0_r[i]);

            TableSetColumnIndex(4);

            char label[8]; snprintf(label, 8, "##e%d", (i << 2));

            if (Selectable(label, false, ImGuiSelectableFlags_AllowOverlap)) {
                OpenPopup("Change register value");
            } SameLine(0.0, 0.0);

            if (BeginPopupContextItem(NULL, ImGuiPopupFlags_MouseButtonLeft)) {
                static char new_value[9];

                PushFont(iris->ui.font_small_code);
                TextDisabled("Edit "); SameLine(0.0, 0.0);
                Text("%s", ee_cop0_r[i]);
                PopFont();

                PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0, 2.0));
                PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0, 8.0));

                PushFont(iris->ui.font_body);
                PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.35, 0.35, 0.35, 0.35));

                AlignTextToFramePadding();
                Text(ICON_MS_EDIT); SameLine();

                SetNextItemWidth(100);
                PushFont(iris->ui.font_code);

                if (InputText("##", new_value, 9, ImGuiInputTextFlags_CharsHexadecimal | ImGuiInputTextFlags_EnterReturnsTrue)) {
                    if (new_value[0])
                        ee->cop0_r[i] = strtoul(new_value, NULL, 16);

                    CloseCurrentPopup();
                }

                PopFont();

                if (Button("Change")) {
                    if (new_value[0])
                        ee->cop0_r[i] = strtoul(new_value, NULL, 16);

                    CloseCurrentPopup();
                } SameLine();

                if (Button("Cancel"))
                    CloseCurrentPopup();

                PopStyleColor();
                PopStyleVar(2);

                PopFont();
                EndPopup();
            }

            TextColored(changed_color(a), "%08x", ee->cop0_r[i]);
        }
    }

    EndTable();

    PopFont();
}

static inline void show_ee_fpu_registers(Instance* iris) {
using namespace ImGui;

    ee::Ee* ee = iris->ps2->ee;

    for (int i = 0; i < 32; i++) {
        if (ee_fpu_prev[i] != ee->f[i].u32)
            ee_fpu_frames[i] = 60;

        ee_fpu_prev[i] = ee->f[i].u32;
    }

    PushFont(iris->ui.font_code);

    if (BeginTable("ee#fpuregisters", 3, ImGuiTableFlags_RowBg | ee_table_sizing)) {
        PushFont(iris->ui.font_small_code);
        TableSetupColumn("Reg");
        TableSetupColumn("u32");
        TableSetupColumn("float");
        TableHeadersRow();
        PopFont();

        for (int i = 0; i < 32; i++) {
            float a = (float)ee_fpu_frames[i] / 60.0f;

            TableNextRow();

            TableSetColumnIndex(0);

            Text("f%-2d", i);

            TableSetColumnIndex(1);

            char label1[8]; snprintf(label1, 8, "##u%d", i);

            if (Selectable(label1, false, ImGuiSelectableFlags_AllowOverlap)) {
                OpenPopup("Change register value");
            } SameLine(0.0, 0.0);

            if (BeginPopupContextItem(NULL, ImGuiPopupFlags_MouseButtonLeft)) {
                static char new_value[9];

                PushFont(iris->ui.font_small_code);
                TextDisabled("Edit "); SameLine(0.0, 0.0);
                Text("f%d ", i); SameLine(0.0, 0.0);
                TextDisabled("(as u32)");
                PopFont();

                PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0, 2.0));
                PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0, 8.0));

                PushFont(iris->ui.font_body);
                PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.35, 0.35, 0.35, 0.35));

                AlignTextToFramePadding();
                Text(ICON_MS_EDIT); SameLine();

                SetNextItemWidth(100);
                PushFont(iris->ui.font_code);

                if (InputText("##", new_value, 9, ImGuiInputTextFlags_CharsHexadecimal | ImGuiInputTextFlags_EnterReturnsTrue)) {
                    if (new_value[0])
                        ee->f[i].u32 = strtoul(new_value, NULL, 16);

                    CloseCurrentPopup();
                }

                PopFont();

                if (Button("Change")) {
                    if (new_value[0])
                        ee->f[i].u32 = strtoul(new_value, NULL, 16);

                    CloseCurrentPopup();
                } SameLine();

                if (Button("Cancel"))
                    CloseCurrentPopup();

                PopStyleColor();
                PopStyleVar(2);

                PopFont();
                EndPopup();
            }

            TextColored(changed_color(a), "%08x", ee->f[i].u32);

            TableSetColumnIndex(2);

            char label2[8]; snprintf(label2, 8, "##f%d", i);

            if (Selectable(label2, false, ImGuiSelectableFlags_AllowOverlap)) {
                OpenPopup("Change register value");
            } SameLine(0.0, 0.0);

            if (BeginPopupContextItem(NULL, ImGuiPopupFlags_MouseButtonLeft)) {
                static char new_value[9];

                PushFont(iris->ui.font_small_code);
                TextDisabled("Edit "); SameLine(0.0, 0.0);
                Text("f%d ", i); SameLine(0.0, 0.0);
                TextDisabled("(as float)");
                PopFont();

                PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0, 2.0));
                PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0, 8.0));

                PushFont(iris->ui.font_body);
                PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.35, 0.35, 0.35, 0.35));

                AlignTextToFramePadding();
                Text(ICON_MS_EDIT); SameLine();

                SetNextItemWidth(100);
                PushFont(iris->ui.font_code);

                if (InputText("##", new_value, 9, ImGuiInputTextFlags_CharsScientific | ImGuiInputTextFlags_EnterReturnsTrue)) {
                    if (new_value[0])
                        ee->f[i].f = strtof(new_value, NULL);

                    CloseCurrentPopup();
                }

                PopFont();

                if (Button("Change")) {
                    if (new_value[0])
                        ee->f[i].f = strtof(new_value, NULL);

                    CloseCurrentPopup();
                } SameLine();

                if (Button("Cancel"))
                    CloseCurrentPopup();

                PopStyleColor();
                PopStyleVar(2);

                PopFont();
                EndPopup();
            }

            TextColored(changed_color(a), "%.7f", ee->f[i].f);
        }
    }

    EndTable();

    PopFont();
}

static inline void show_vu0_float(Instance* iris) {
    using namespace ImGui;

    vu::Vu* vu0 = iris->ps2->ee->vu0;

    for (int i = 0; i < 32; i++) {
        for (int j = 0; j < 4; j++) {
            if (vu0f_prev[i].u32[j] != vu0->vf[i].u32[j])
                vu0f_frames[i].u32[j] = 60;
        }

        vu0f_prev[i] = vu0->vf[i];
    }

    PushFont(iris->ui.font_code);

    if (BeginTable("ee#registers", 5, ImGuiTableFlags_RowBg | ee_table_sizing)) {
        PushFont(iris->ui.font_small_code);
        TableSetupColumn("Reg");
        TableSetupColumn("W");
        TableSetupColumn("Z");
        TableSetupColumn("Y");
        TableSetupColumn("X");
        TableHeadersRow();
        PopFont();

        for (int i = 0; i < 32; i++) {
            TableNextRow();

            TableSetColumnIndex(0);

            Text("vf%02d", i);

            for (int j = 0; j < 4; j++) {
                float a = (float)vu0f_frames[i].u32[j] / 60.0f;

                TableSetColumnIndex(1+(3-j));

                char label[5]; snprintf(label, 5, "##%02x", (i << 2) | j);

                if (Selectable(label, false, ImGuiSelectableFlags_AllowOverlap)) {
                    OpenPopup("Change register value");
                } SameLine(0.0, 0.0);

                if (BeginPopupContextItem(NULL, ImGuiPopupFlags_MouseButtonLeft)) {
                    static char new_value[9];

                    PushFont(iris->ui.font_small_code);
                    TextDisabled("Edit "); SameLine(0.0, 0.0);
                    Text("vf%02d", i); SameLine(0.0, 0.0);
                    TextDisabled(" (%c field)", "XYZW"[j]);
                    PopFont();

                    PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0, 2.0));
                    PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0, 8.0));

                    PushFont(iris->ui.font_body);
                    PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.35, 0.35, 0.35, 0.35));

                    AlignTextToFramePadding();
                    Text(ICON_MS_EDIT); SameLine();

                    SetNextItemWidth(100);
                    PushFont(iris->ui.font_code);

                    if (vu0f_float) {
                        if (InputText("##", new_value, 9, ImGuiInputTextFlags_CharsScientific | ImGuiInputTextFlags_EnterReturnsTrue)) {
                            if (new_value[0])
                                vu0->vf[i].f[j] = strtof(new_value, NULL);

                            CloseCurrentPopup();
                        }
                    } else {
                        if (InputText("##", new_value, 9, ImGuiInputTextFlags_CharsHexadecimal | ImGuiInputTextFlags_EnterReturnsTrue)) {
                            if (new_value[0])
                                vu0->vf[i].u32[j] = strtoul(new_value, NULL, 16);

                            CloseCurrentPopup();
                        }
                    }

                    PopFont();

                    if (Button("Change")) {
                        if (vu0f_float) {
                            if (new_value[0])
                                vu0->vf[i].f[j] = strtof(new_value, NULL);
                        } else {
                            if (new_value[0])
                                vu0->vf[i].u32[j] = strtoul(new_value, NULL, 16);
                        }
                        CloseCurrentPopup();
                    } SameLine();

                    if (Button("Cancel"))
                        CloseCurrentPopup();

                    PopStyleColor();
                    PopStyleVar(2);

                    PopFont();
                    EndPopup();
                }

                if (vu0f_float) {
                    TextColored(changed_color(a), "%.7f", vu0->vf[i].f[j]);
                } else {
                    TextColored(changed_color(a), "%08x", vu0->vf[i].u32[j]);
                }
            }
        }

        EndTable();
    }

    PopFont();
}

static inline void show_vu0_integer(Instance* iris) {
    using namespace ImGui;

    vu::Vu* vu0 = iris->ps2->ee->vu0;

    for (int i = 0; i < 32; i++) {
        if (vu0i_prev[i] != (i < 16 ? vu0->vi[i] : vu0->cr[i-16]))
            vu0i_frames[i] = 60;

        vu0i_prev[i] = i < 16 ? vu0->vi[i] : vu0->cr[i-16];
    }

    PushFont(iris->ui.font_code);

    if (BeginTable("ee#cop0registers", 5, ImGuiTableFlags_RowBg | ee_table_sizing)) {
        PushFont(iris->ui.font_small_code);
        TableSetupColumn("Reg");
        TableSetupColumn("96-127");
        TableSetupColumn("64-95");
        TableSetupColumn("32-63");
        TableSetupColumn("0-31");
        TableHeadersRow();
        PopFont();

        for (int i = 0; i < 32; i++) {
            float a = (float)vu0i_frames[i] / 60.0f;

            TableNextRow();

            TableSetColumnIndex(0);

            Text("%s", vu0i_regs[i]);

            TableSetColumnIndex(4);

            char label[8]; snprintf(label, 8, "##e%d", (i << 2));

            if (Selectable(label, false, ImGuiSelectableFlags_AllowOverlap)) {
                OpenPopup("Change register value");
            } SameLine(0.0, 0.0);

            if (BeginPopupContextItem(NULL, ImGuiPopupFlags_MouseButtonLeft)) {
                static char new_value[9];

                PushFont(iris->ui.font_small_code);
                TextDisabled("Edit "); SameLine(0.0, 0.0);
                Text("%s", vu0i_regs[i]);
                PopFont();

                PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0, 2.0));
                PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0, 8.0));

                PushFont(iris->ui.font_body);
                PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.35, 0.35, 0.35, 0.35));

                AlignTextToFramePadding();
                Text(ICON_MS_EDIT); SameLine();

                SetNextItemWidth(100);
                PushFont(iris->ui.font_code);

                if (InputText("##", new_value, 9, ImGuiInputTextFlags_CharsHexadecimal | ImGuiInputTextFlags_EnterReturnsTrue)) {
                    if (new_value[0]) {
                        if (i < 16) {
                            vu0->vi[i] = strtoul(new_value, NULL, 16);
                        } else {
                            vu0->cr[i-16] = strtoul(new_value, NULL, 16);
                        }
                    }

                    CloseCurrentPopup();
                }

                PopFont();

                if (Button("Change")) {
                    if (i < 16) {
                        vu0->vi[i] = strtoul(new_value, NULL, 16);
                    } else {
                        vu0->cr[i-16] = strtoul(new_value, NULL, 16);
                    }

                    CloseCurrentPopup();
                } SameLine();

                if (Button("Cancel"))
                    CloseCurrentPopup();

                PopStyleColor();
                PopStyleVar(2);

                PopFont();
                EndPopup();
            }

            TextColored(changed_color(a), "%08x", i < 16 ? vu0->vi[i] : vu0->cr[i-16]);
        }
    }

    EndTable();

    PopFont();
}

static inline void show_iop_main_registers(Instance* iris) {
    using namespace ImGui;

    PushFont(iris->ui.font_code);

    iop::Iop* iop = iris->ps2->iop;

    for (int i = 0; i < 32; i++) {
        if (iop_prev[i] != iop->r[i])
            iop_frames[i] = 60;

        iop_prev[i] = iop->r[i];
    }

    if (BeginTable("table3", 4, ImGuiTableFlags_RowBg | iop_table_sizing)) {
        for (int i = 0; i < 32;) {
            TableNextRow();

            for (int x = 0; (x < 4) && (i < 32); x++) {
                float a = (float)iop_frames[i] / 60.0f;

                char id[5]; snprintf(id, 5, "##%02u", i);

                TableSetColumnIndex(x);

                if (Selectable(id, false, ImGuiSelectableFlags_AllowOverlap)) {
                    OpenPopup("Change register value");
                } SameLine(0.0, 0.0);

                if (BeginPopupContextItem(NULL, ImGuiPopupFlags_MouseButtonLeft)) {
                    static char new_value[9];

                    PushFont(iris->ui.font_small_code);
                    TextDisabled("Edit %s", mips_cc_r[i]);
                    PopFont();

                    PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0, 2.0));
                    PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0, 8.0));

                    PushFont(iris->ui.font_body);
                    PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.35, 0.35, 0.35, 0.35));

                    AlignTextToFramePadding();
                    Text(ICON_MS_EDIT); SameLine();

                    SetNextItemWidth(100);
                    PushFont(iris->ui.font_code);

                    if (InputText("##", new_value, 9, ImGuiInputTextFlags_CharsHexadecimal | ImGuiInputTextFlags_EnterReturnsTrue)) {
                        if (new_value[0])
                            iop->r[i] = strtoul(new_value, NULL, 16);

                        CloseCurrentPopup();
                    }

                    PopFont();

                    if (Button("Change")) {
                        if (new_value[0])
                            iop->r[i] = strtoul(new_value, NULL, 16);

                        CloseCurrentPopup();
                    } SameLine();

                    if (Button("Cancel"))
                        CloseCurrentPopup();

                    PopStyleColor();
                    PopStyleVar(2);

                    PopFont();
                    EndPopup();
                }

                SameLine(0.0, 0.0);

                Text("%2s", mips_cc_r[i]); SameLine();
                TextColored(changed_color(a), "%08x", iop->r[i]);

                ++i;
            }
        }

        EndTable();
    }

    PopFont();
}

static inline void show_work_in_progress(Instance* iris) {
    using namespace ImGui;

    Text("Work-in-progress!");
}

static const char* sizing_combo_items[] = {
    ICON_MS_FIT_WIDTH " Fixed fit",
    ICON_MS_FULLSCREEN " Fixed same",
    ICON_MS_FULLSCREEN " Stretch prop",
    ICON_MS_FULLSCREEN " Stretch same"
};

static ImGuiTableFlags table_sizing_flags[] = {
    ImGuiTableFlags_SizingFixedFit,
    ImGuiTableFlags_SizingFixedSame,
    ImGuiTableFlags_SizingStretchProp,
    ImGuiTableFlags_SizingStretchSame
};

static int ee_sizing_combo = 3;
static int iop_sizing_combo = 0;

static const char* ee_reg_group_names[] = {
    "Main",
    "COP0",
    "FPU",
    "VU0f",
    "VU0i"
};

static int ee_reg_group = 0;

void EeState::on_tick() {
    for (int i = 0; i < 32; i++) {
        if (ee_fpu_frames[i])
            ee_fpu_frames[i]--;

        if (ee_cop0_frames[i])
            ee_cop0_frames[i]--;

        if (vu0i_frames[i])
            vu0i_frames[i]--;

        for (int j = 0; j < 4; j++)
            if (ee_frames[i].u32[j])
                ee_frames[i].u32[j]--;

        for (int j = 0; j < 4; j++)
            if (vu0f_frames[i].u32[j])
                vu0f_frames[i].u32[j]--;
    }
}

void EeState::on_render() {
    using namespace ImGui;

    if (BeginMenuBar()) {
        if (imgui::BeginMenu("Settings")) {
            if (imgui::BeginMenu(ICON_MS_CROP " Sizing")) {
                for (int i = 0; i < 4; i++) {
                    if (imgui::Selectable(sizing_combo_items[i], i == ee_sizing_combo)) {
                        ee_table_sizing = table_sizing_flags[i];
                        ee_sizing_combo = i;
                    }
                }

                ImGui::EndMenu();
            }

            imgui::MenuItem("Display VU0f as floats", nullptr, &vu0f_float);

            ImGui::EndMenu();
        }

        EndMenuBar();
    }

    PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 3.0f));
    imgui::segmented("##ee_reg_groups", &ee_reg_group, ee_reg_group_names, 5);
    PopStyleVar();

    if (BeginChild("ee#child")) {
        switch (ee_reg_group) {
            case 0: {
                show_ee_main_registers(iris);
            } break;

            case 1: {
                show_ee_cop0_registers(iris);
            } break;

            case 2: {
                show_ee_fpu_registers(iris);
            } break;

            case 3: {
                show_vu0_float(iris);
            } break;

            case 4: {
                show_vu0_integer(iris);
            } break;
        }

        EndChild();
    }
}

void IopState::on_tick() {
    for (int i = 0; i < 32; i++)
        if (iop_frames[i])
            iop_frames[i]--;
}

void IopState::on_render() {
    using namespace ImGui;

    if (BeginMenuBar()) {
        if (imgui::BeginMenu("Settings")) {
            if (imgui::BeginMenu(ICON_MS_CROP " Sizing")) {
                for (int i = 0; i < 4; i++) {
                    if (imgui::Selectable(sizing_combo_items[i], i == iop_sizing_combo)) {
                        iop_table_sizing = table_sizing_flags[i];
                        iop_sizing_combo = i;
                    }
                }

                ImGui::EndMenu();
            }

            ImGui::EndMenu();
        }

        EndMenuBar();
    }
    if (BeginChild("iop#child")) {
        show_iop_main_registers(iris);

        EndChild();
    }
}

}