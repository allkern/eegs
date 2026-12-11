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
#include "ps2.hpp"

namespace iris {

static int core0_selected = -1;
static int core1_selected = -1;

static float selected_adsr[120];
static int adsr_index;

const char* get_adsr_stage_name(int s) {
    switch (s) {
        case 0: return "Attack";
        case 1: return "Decay";
        case 2: return "Sustain";
        case 3: return "Release";
        case 4: return "End";
    }

    return "None";
}

void show_spu2_core(Instance* iris, int c) {
    using namespace ImGui;

    const spu2::Core* core = &iris->ps2->spu2->c[c];

    bool* mute = c ? iris->audio.core1_mute : iris->audio.core0_mute;
    int* solo = c ? &iris->audio.core1_solo : &iris->audio.core0_solo;
    int* selected = c ? &core1_selected : &core0_selected;

    Text("IRQ address: %08x", core->irqa);

    char id[] = "##spu2coreX";

    id[10] = '0' + c;

    if (BeginTable(id, 7, ImGuiTableFlags_RowBg)) {
        PushFont(iris->ui.font_small_code);
        TableSetupColumn("Voice");
        TableSetupColumn("ENVX");
        TableSetupColumn("NAX");
        TableSetupColumn("SSA");
        TableSetupColumn("LSAX");
        TableSetupColumn("Stage");
        TableSetupColumn("Cycles");
        TableHeadersRow();
        PopFont();

        for (int i = 0; i < 24; i++) {
            TableNextRow();

            TableSetColumnIndex(0);

            char voice[9]; snprintf(voice, 9, "Voice %d", i);

            if (Selectable(voice, i == *selected)) {
                if (i == *selected) {
                    *selected = -1;
                } else {
                    *selected = i;
                }
            }

            TableSetColumnIndex(1);

            PushFont(iris->ui.font_code);
            Text("%04x", core->v[i].envx);

            TableSetColumnIndex(2);

            Text("%08x", core->v[i].nax);
            
            TableSetColumnIndex(3);
            
            Text("%08x", core->v[i].ssa);
            
            TableSetColumnIndex(4);
            
            Text("%08x", core->v[i].lsax);
            
            TableSetColumnIndex(5);
            PopFont();
            Text("%s", get_adsr_stage_name(core->v[i].adsr_phase));
            
            TableSetColumnIndex(6);
            Text("%d", core->v[i].adsr_cycles);
        }

        EndTable();
    }
}

void show_spu2_tab(Instance* iris, int c) {
    using namespace ImGui;

    const spu2::Core* core = &iris->ps2->spu2->c[c];

    show_spu2_core(iris, c);

    Separator();

    int* selected = c ? &core1_selected : &core0_selected;

    if (*selected == -1) {
        Text("No voice selected");

        return;
    }

    if (adsr_index == 119) {
        for (int i = 0; i < 119; i++)
            selected_adsr[i] = selected_adsr[i+1];

        selected_adsr[119] = core->v[*selected].envx / 32767.0f;
    } else {
        selected_adsr[adsr_index++] = core->v[*selected].envx / 32767.0f;
    }

    PlotLines("ADSR", selected_adsr, IM_ARRAYSIZE(selected_adsr), 0, NULL, 0.0f, 1.0f, { 250.0, 80.0 });
}

void Spu2Debugger::on_render() {
    using namespace ImGui;

    const spu2::Spu2* spu2 = iris->ps2->spu2;

    if (BeginTabBar("##spu2tabbar")) {
        if (imgui::BeginTabItem("CORE0")) {
            show_spu2_tab(iris, 0);

            EndTabItem();
        }

        if (imgui::BeginTabItem("CORE1")) {
            show_spu2_tab(iris, 1);

            EndTabItem();
        }

        EndTabBar();
    }
}

}