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

#include "res/IconsMaterialSymbols.h"
#include "portable-file-dialogs.h"

#include "rom.hpp"

namespace iris {

static int is_valid(const char* path) {
    FILE* f = fopen(path, "rb");

    if (!f)
        return 0;

    fseek(f, 0, SEEK_END);

    size_t size = ftell(f);

    fseek(f, 0, SEEK_SET);

    size_t capacity = 0x400000;

    while (capacity < size)
        capacity *= 2;

    uint8_t* buf = new uint8_t[capacity]();

    fread(buf, 1, size, f);

    int valid = rom::is_valid(rom::Type::ROM0, buf, capacity);

    fclose(f);

    delete[] buf;

    return valid ? 2 : 1;
}

void BiosSetting::show_memory_card_stage() {
    using namespace ImGui;

    if (BeginChild("##iconchild", ImVec2(100.0, 0.0), ImGuiChildFlags_AutoResizeY)) {
        Image((ImTextureID)(intptr_t)iris->ui.iris_icon.descriptor_set, ImVec2(100.0, 100.0));
    } EndChild(); SameLine(0.0, 10.0);

    if (BeginChild("##textchild", ImVec2(360.0, 0.0), ImGuiChildFlags_AutoResizeY)) {
        PushFont(iris->ui.font_heading);
        Text("Done!");
        PopFont();

        Separator();

        Text("You may now close this window and start using Iris.\n\n"
            "Additionally you might want to check out the settings\n"
            "menu to configure memory cards, display, audio, and\n"
            "input options.\n\n"
        );

        Text(ICON_MS_WARNING " Please note that Iris is a work-in-progress emulator.\n"
            "You might encounter bugs or experience poor performance\n"
            "in general. We will appreciate any feedback or bug reports\n"
            "you may provide.\n\n"
        );

        Text("You can report issues or provide feedback at:");

        TextLinkOpenURL("https://github.com/allkern/iris/issues");

        Separator();

        if (Button("Done")) {
            CloseCurrentPopup();

            open = false;

            if (open_settings) {
                iris->applets.settings.show();
            }
        } SameLine();

        Checkbox("Open settings menu", &open_settings);
    } EndChild();
}

void BiosSetting::show_bios_stage() {
    using namespace ImGui;

    PushFont(iris->ui.font_heading);
    Text("Welcome to Iris!");
    PopFont();
    Separator();
    Text(
        "Iris requires a PlayStation 2 BIOS file in order to run.\n\n"
        "Please select one using the box below or provide one using the\n"
        "command line arguments."
    );

    if (InputTextWithHint("##BIOS", "e.g. scph10000.bin", buf, sizeof(buf), ImGuiInputTextFlags_EscapeClearsAll | ImGuiInputTextFlags_EnterReturnsTrue)) {
        bios_checked = true;
        bios_valid = is_valid(buf);
    }

    SameLine();

    if (Button(ICON_MS_FOLDER)) {
        audio::mute(iris);

        auto f = pfd::open_file("Select BIOS file", "", {
            "All File Types (*.bin; *.rom0)", "*.bin *.rom0",
            "All Files (*.*)", "*"
        });

        while (!f.ready());

        audio::unmute(iris);

        if (f.result().size()) {
            strncpy(buf, f.result().at(0).c_str(), sizeof(buf));

            bios_checked = true;
            bios_valid = is_valid(buf);
        }
    }

    if (bios_checked) {
        ImVec4 col = bios_valid ? imgui::BADGE_GREEN : imgui::BADGE_AMBER;
        const char* text = nullptr;

        switch (bios_valid) {
            case 0: {
                col = imgui::BADGE_RED;
                text = ICON_MS_CLOSE " Couldn't open the specified file.";
            } break;

            case 1: {
                col = imgui::BADGE_AMBER;
                text = ICON_MS_WARNING " BIOS is unknown, it might not work as expected.";
            } break;

            case 2: {
                col = imgui::BADGE_GREEN;
                text = ICON_MS_CHECK " BIOS is known!";
            } break;
        }

        imgui::badge(text, col);
    }

    // To-do: Add file validation

    Separator();

    BeginDisabled(!bios_valid || !buf[0]);

    if (Button("Next")) {
        iris->paths.bios_path = buf;
        iris->dump_to_file = true;

        if (!ps2::load_bios(iris->ps2, iris->paths.bios_path.c_str())) {
            push_info(iris, "Couldn't load BIOS");

            stage = 0;
        } else {
            emu::load_rom_files(iris);

            stage = 1;
        }
    }

    EndDisabled();
}

bool BiosSetting::begin() {
    using namespace ImGui;

    OpenPopup(title);

    SetNextWindowPos(GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));

    begun = BeginPopupModal(title, NULL, ImGuiWindowFlags_AlwaysAutoResize);

    return begun;
}

void BiosSetting::end() {
    if (begun)
        ImGui::EndPopup();
}

void BiosSetting::on_render() {
    switch (stage) {
        case 0: show_bios_stage(); break;
        case 1: show_memory_card_stage(); break;
    }
}

}
