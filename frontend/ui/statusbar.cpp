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

#include "imgui_internal.h"

#include "iris.hpp"
#include "imgui.hpp"

#include "res/IconsMaterialSymbols.h"
#include "ps2.hpp"

namespace iris {

int get_format_bpp(int psm) {
    switch (psm) {
        case gs::PSMCT32: return 32;
        case gs::PSMCT24: return 24;
        case gs::PSMCT16:
        case gs::PSMCT16S: return 16;
    }

    return 0;
}

static void show_profiling_status(Instance* iris) {
    using namespace ImGui;

    if (!is_profiling(iris)) {
        return;
    }

    SeparatorEx(ImGuiSeparatorFlags_Vertical);
    Text("Profiling %.1f s", profiling_elapsed_seconds(iris));
}

void show_status_bar(Instance* iris) {
    using namespace ImGui;

    if (imgui::BeginMainStatusBar()) {
        static const char* const modes[] = {
            "Progressive",
            "Interlaced (Field)",
            "Progressive",
            "Interlaced (Frame)"
        };

        static const char* const renderers[] = {
            "Null",
            "Software",
            "Hardware (Vulkan)"
        };

        int dispfb = 0;

        char buf[128];

        snprintf(buf, 128, "%s", emu::get_current_system_name(iris));

        float width = CalcTextSize(buf).x;

        ImVec4 col = GetStyleColorVec4(ImGuiCol_Text);

        col.w = 0.2;

        PushStyleColor(ImGuiCol_Separator, col);
        PushStyleVarX(ImGuiStyleVar_ItemSpacing, 4.0f);

        SetCursorPosX(5.0);

        if (!iris->vk.image.image) {
            Text("%s", renderers[iris->renderer_backend]);
            SeparatorEx(ImGuiSeparatorFlags_Vertical);
            Text("No image");
            SeparatorEx(ImGuiSeparatorFlags_Vertical);
            Text("%.1f fps", GetIO().Framerate);

            show_profiling_status(iris);

            SetCursorPosX(GetWindowWidth() - width - 5);
            Text("%s", buf);
        } else {
            // | %dx%d | %dx%d | %s | %dbpp | %.1f fps",
            Text("%s", renderers[iris->renderer_backend]);
            SeparatorEx(ImGuiSeparatorFlags_Vertical);
            Text("%dx%d", iris->render_width, iris->render_height);
            SeparatorEx(ImGuiSeparatorFlags_Vertical);
            Text("%dx%d", iris->vk.image.width, iris->vk.image.height);
            SeparatorEx(ImGuiSeparatorFlags_Vertical);
            Text("%s", modes[iris->ps2->gs->smode2 & 3]);
            SeparatorEx(ImGuiSeparatorFlags_Vertical);
            Text("%.1f fps", GetIO().Framerate);

            show_profiling_status(iris);

            SetCursorPosX(GetWindowWidth() - width - 5);
            Text("%s", buf);
        }

        PopStyleColor();
        PopStyleVar();

        // if (vp_w) {
        //     Text(ICON_MS_MONITOR " %s | %dx%d | %dx%d | %s | %dbpp | %.1f fps",
        //         "None", // renderer_get_name(iris->ctx),
        //         disp_w, disp_h,
        //         vp_w, vp_h,
        //         mode == 3 ? "Interlaced" : "Progressive",
        //         get_format_bpp(disp_fmt),
        //         GetIO().Framerate
        //     );

        //     // iris->avg_frames++;
        //     // iris->avg_fps += iris->fps;
        // } else {
        //     Text(ICON_MS_MONITOR " %s | No image",
        //         "None" // renderer_get_name(iris->ctx)
        //     );
        // }

        imgui::EndMainStatusBar();
    }
}
    
}