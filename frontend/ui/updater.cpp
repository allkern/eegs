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
#include <ctime>
#include <string>
#include <string_view>

#include <fmt/format.h>

#include "iris.hpp"
#include "config.hpp"

#include "imgui_internal.h"

#include "res/IconsMaterialSymbols.h"

namespace iris {

static constexpr float ICON_SIZE = 40.0F;
static constexpr float FOOTER_GAP = 6.0F;
static constexpr float BUTTON_MIN_WIDTH = 90.0F;
static constexpr float ARROW_SCALE = 0.7F;
static constexpr int CHANGELOG_VISIBLE_ROWS = 10;
static constexpr size_t COMMIT_SHORT_SIZE = 7;

void request_update_check(Instance* iris, bool manual) {
    if (!updater::start_check(iris->updates.checker)) {
        return;
    }

    iris->updates.manual = manual;

    iris_info(&iris->log.updater, "Checking for updates");
}

static void handle_update_result(Instance* iris, updater::CheckResult& result) {
    const bool manual = iris->updates.manual;

    if (!result.ok) {
        iris_warning(&iris->log.updater, "Couldn't check for updates: {}", result.error);

        if (manual) {
            push_info(iris, "Couldn't check for updates");
        }

        return;
    }

    if (!result.available) {
        iris_info(&iris->log.updater, "Iris is up to date (latest release is {})", result.manifest.version_text);

        if (manual) {
            push_info(iris, "Iris is up to date");
        }

        return;
    }

    iris_info(&iris->log.updater, "Iris {} is available", result.manifest.version_text);

    const bool skipped = result.manifest.version_text == iris->updates.skipped_version;

    if (skipped && !manual) {
        return;
    }

    const bool in_game = !iris->loaded.empty() || !iris->arcade_id.empty();
    const bool playing = in_game && !iris->debug.pause;

    iris->updates.manifest = std::move(result.manifest);

    if (playing && !manual) {
        push_info(iris, "Iris " + iris->updates.manifest.version_text + " is available, see Help > Check for updates");

        return;
    }

    iris->applets.updater.show();
}

static std::string format_date(int64_t unix_time) {
    time_t t = (time_t)unix_time;
    tm local = {};

#ifdef _WIN32
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif

    char buf[32];

    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &local);

    return buf;
}

static std::string format_version(const std::string& version, int64_t date) {
    if (!date) {
        return version;
    }

    return fmt::format("{} ({})", version, format_date(date));
}

static std::string plural(int64_t count, const char* unit) {
    return fmt::format("{} {}{}", count, unit, count == 1 ? "" : "s");
}

static std::string format_age(int64_t seconds) {
    int64_t days = seconds / 86400;
    int64_t hours = seconds % 86400 / 3600;
    int64_t minutes = seconds % 3600 / 60;

    if (days) {
        return plural(days, "day") + " and " + plural(hours, "hour");
    }

    if (hours) {
        return plural(hours, "hour") + " and " + plural(minutes, "minute");
    }

    return plural(minutes, "minute");
}

static ImU32 footer_color() {
    using namespace ImGui;

    ImVec4 color = GetStyleColorVec4(ImGuiCol_TitleBgCollapsed);

    // color.x *= 0.8f;
    // color.y *= 0.8f;
    // color.z *= 0.8f;

    return GetColorU32(color);
}

static bool disclosure(const char* label, bool* open) {
    using namespace ImGui;

    const ImGuiStyle& style = GetStyle();
    const ImVec2 label_size = CalcTextSize(label);
    const float arrow_width = GetFontSize();

    const ImVec2 size(
        style.FramePadding.x * 2.0F + arrow_width + style.ItemInnerSpacing.x + label_size.x,
        GetFrameHeight()
    );

    const ImVec2 pos = GetCursorScreenPos();
    const bool pressed = InvisibleButton(label, size);

    if (pressed) {
        *open = !*open;
    }

    const bool hovered = IsItemHovered();
    const bool active = IsItemActive();

    ImDrawList* draw_list = GetWindowDrawList();

    if (hovered || active) {
        const ImGuiCol background = active ? ImGuiCol_ButtonActive : ImGuiCol_ButtonHovered;

        draw_list->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), GetColorU32(background), style.FrameRounding);
    }

    const ImVec2 text_pos(pos.x + style.FramePadding.x + arrow_width + style.ItemInnerSpacing.x, pos.y + style.FramePadding.y);
    const float arrow_offset = GetFontSize() * (1.0F - ARROW_SCALE) * 0.5F;
    const ImVec2 arrow_pos(pos.x + style.FramePadding.x, text_pos.y + arrow_offset);
    const ImGuiDir direction = *open ? ImGuiDir_Down : ImGuiDir_Right;

    RenderArrow(draw_list, arrow_pos, GetColorU32(ImGuiCol_Text), direction, ARROW_SCALE);

    draw_list->AddText(text_pos, GetColorU32(ImGuiCol_Text), label);

    return *open;
}

// static void split_subject(std::string_view subject, std::string_view* area, std::string_view* change) {
//     const size_t colon = subject.find(": ");
//     const bool has_area = colon != std::string_view::npos && subject.substr(0, colon).find(' ') == std::string_view::npos;

//     if (!has_area) {
//         *area = {};
//         *change = subject;

//         return;
//     }

//     *area = subject.substr(0, colon);
//     *change = subject.substr(colon + 2);
// }

static void changelog_table(Instance* iris, const std::vector<updater::ChangelogEntry>& changelog) {
    using namespace ImGui;

    const ImGuiStyle& style = GetStyle();
    const int visible_rows = (std::min)((int)changelog.size(), CHANGELOG_VISIBLE_ROWS) + 1;
    const float row_height = GetTextLineHeight() + style.CellPadding.y * 2.0F;
    const float table_height = visible_rows * row_height;

    const ImGuiTableFlags flags =
        ImGuiTableFlags_ScrollY |
        ImGuiTableFlags_RowBg |
        ImGuiTableFlags_SizingFixedFit;

    if (!BeginTable("##changelog", 2, flags, ImVec2(0.0F, table_height))) {
        return;
    }

    // TableSetupScrollFreeze(0, 1);
    // TableSetupColumn("Commit", ImGuiTableColumnFlags_WidthFixed);
    // TableSetupColumn("Area", ImGuiTableColumnFlags_WidthFixed);
    // TableSetupColumn("Change", ImGuiTableColumnFlags_WidthStretch);
    // TableHeadersRow();

    PushFont(iris->ui.font_code);

    for (size_t i = 0; i < changelog.size(); i++) {
        const updater::ChangelogEntry& entry = changelog[i];

        // std::string_view area;
        // std::string_view change;

        // split_subject(entry.subject, &area, &change);

        TableNextRow();

        TableNextColumn();

        if (!entry.commit.empty()) {
            const std::string short_hash = entry.commit.substr(0, COMMIT_SHORT_SIZE);

            PushID((int)i);
            
            TextLinkOpenURL(short_hash.c_str(), updater::commit_url(entry.commit).c_str());
            
            PopID();
        }

        // TableNextColumn();
        // TextUnformatted(area.data(), area.data() + area.size());

        TableNextColumn();
        // PushTextWrapPos(0.0F);
        TextUnformatted(entry.subject.data(), entry.subject.data() + entry.subject.size());
        // PopTextWrapPos();
    }

    PopFont();

    EndTable();
}

bool Updater::begin() {
    using namespace ImGui;

    if (GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable && !GetIO().ConfigViewportsNoDecoration) {
        flags |= ImGuiWindowFlags_NoTitleBar;
    }

    SetNextWindowPos(GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5F, 0.5F));

    const bool closable = state != STATE_INSTALLING;

    return Begin(title, closable ? &open : nullptr, flags);
}

void Updater::on_open() {
    if (state == STATE_FAILED) {
        state = STATE_PROMPT;
    }
}

void Updater::on_tick() {
    updater::CheckResult check;

    if (iris->updates.checker && updater::poll_check(iris->updates.checker, &check)) {
        handle_update_result(iris, check);
    }

    updater::InstallResult install;

    if (!iris->updates.installer || !updater::poll_install(iris->updates.installer, &install)) {
        return;
    }

    if (install.ok) {
        iris_info(&iris->log.updater, "Installed Iris {}, restart to finish updating", iris->updates.manifest.version_text);

        executable = install.executable;
        state = STATE_INSTALLED;

        iris->updates.previous_version = STR(_IRIS_VERSION);
        iris->updates.has_backup = false;

        show();

        return;
    }

    if (install.cancelled) {
        iris_info(&iris->log.updater, "Update cancelled");

        state = STATE_PROMPT;

        return;
    }

    iris_warning(&iris->log.updater, "Couldn't install the update: {}", install.error);

    error = install.error;
    state = STATE_FAILED;

    blocker_version.clear();

    show();
}

void Updater::refresh_blocker() {
    const updater::Manifest& manifest = iris->updates.manifest;

    const bool stale = blocker_version != manifest.version_text;
    const bool installing = iris->updates.installer && updater::is_installing(iris->updates.installer);

    if (!stale || installing) {
        return;
    }

    blocker = updater::install_blocker(manifest);
    blocker_version = manifest.version_text;

    if (!blocker.empty()) {
        iris_info(&iris->log.updater, "Updates can't be installed: {}", blocker);
    }
}

void Updater::start_install() {
    const updater::Manifest& manifest = iris->updates.manifest;

    if (!blocker.empty()) {
        return;
    }

    if (!updater::start_install(iris->updates.installer, manifest)) {
        return;
    }

    iris_info(&iris->log.updater, "Downloading Iris {}", manifest.version_text);

    state = STATE_INSTALLING;
}

void Updater::restart() {
    request_relaunch(iris, executable);
}

void request_relaunch(Instance* iris, const std::filesystem::path& executable) {
    iris->updates.relaunch = executable;

    SDL_Event event = {};

    event.type = SDL_EVENT_QUIT;

    SDL_PushEvent(&event);
}

bool restore_previous_version(Instance* iris) {
    std::filesystem::path executable;
    std::string error;

    if (!updater::restore_backup(&executable, &error)) {
        iris_warning(&iris->log.updater, "Couldn't restore the previous version: {}", error);

        push_info(iris, "Couldn't restore the previous version");

        return false;
    }

    const std::string current = STR(_IRIS_VERSION);

    iris_info(&iris->log.updater, "Restored the previous version, restarting");

    iris->updates.skipped_version = current;
    iris->updates.previous_version = current;

    request_relaunch(iris, executable);

    return true;
}

static const char* stage_text(updater::InstallStage stage) {
    switch (stage) {
        case updater::INSTALL_DOWNLOADING: return "Downloading the update...";
        case updater::INSTALL_VERIFYING: return "Verifying the update...";
        case updater::INSTALL_INSTALLING: return "Installing the update...";
        default: return "Preparing the update...";
    }
}

static std::string format_size(int64_t bytes) {
    return fmt::format("{:.1f} MB", (double)bytes / (1024.0 * 1024.0));
}

static float buttons_start(float line_start, float right_edge, float button_width, int count) {
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float width = button_width * count + spacing * (count - 1);

    return (std::max)(right_edge - width, line_start);
}

void Updater::render_status(float wrap_width) {
    using namespace ImGui;

    const updater::Manifest& manifest = iris->updates.manifest;
    const bool in_game = !iris->loaded.empty() || !iris->arcade_id.empty();
    const bool has_changelog = !manifest.changelog.empty();

    switch (state) {
        case STATE_PROMPT: {
            TextUnformatted("Do you want to update?");

            NewLine();

            if (has_changelog) {
                TextUnformatted("To see what's new, check the changelog below or visit the ");
            } else {
                TextUnformatted("To see what's new, visit the ");
            }
        } break;

        case STATE_INSTALLING: {
            updater::InstallProgress progress = updater::install_progress(iris->updates.installer);

            TextUnformatted(stage_text(progress.stage));

            NewLine();

            TextUnformatted("You can keep using Iris while the update downloads, or visit the ");
        } break;

        case STATE_INSTALLED: {
            Text("Iris %s has been installed.", manifest.version_text.c_str());

            NewLine();

            if (in_game) {
                TextUnformatted("Restarting will close the running game, make sure to save first.");
            } else {
                TextUnformatted("Restart Iris to start using the new version.");
            }

            return;
        }

        case STATE_FAILED: {
            TextUnformatted("The update couldn't be installed.");

            std::string sentence = error;

            if (!sentence.empty()) {
                sentence[0] = (char)toupper((unsigned char)sentence[0]);
            }

            PushTextWrapPos(GetCursorPosX() + wrap_width);
            TextWrapped("%s.", sentence.c_str());
            PopTextWrapPos();

            NewLine();

            TextUnformatted("You can download it manually from the ");
        } break;
    }

    SameLine(0.0F, 0.0F);
    TextLinkOpenURL("release page", updater::release_page_url(manifest).c_str());
    SameLine(0.0F, 0.0F);
    TextUnformatted(".");

    const bool show_warning = state == STATE_PROMPT && !blocker.empty();

    if (!show_warning) {
        return;
    }

    NewLine();

    PushStyleColor(ImGuiCol_Text, ImVec4(211.0F / 255.0f, 167.0f / 255.0f, 30.0f / 255.0f, 1.0F));
    PushTextWrapPos(GetCursorPosX() + wrap_width);
    TextWrapped(ICON_MS_WARNING " %s", blocker.c_str());
    PopTextWrapPos();
    PopStyleColor();
}

void Updater::render_footer(float button_width, bool has_changelog) {
    using namespace ImGui;

    const updater::Manifest& manifest = iris->updates.manifest;
    const ImGuiStyle& style = GetStyle();

    const float line_start = GetCursorPosX();
    const float right_edge = line_start + GetContentRegionAvail().x;
    const ImVec2 button_size(button_width, 0.0F);

    if (state == STATE_INSTALLING) {
        updater::InstallProgress progress = updater::install_progress(iris->updates.installer);

        const bool downloading = progress.stage == updater::INSTALL_DOWNLOADING;
        const bool known_size = progress.total > 0;
        const float fraction = known_size ? (float)progress.received / (float)progress.total : 0.0F;
        const float bar_width = (std::max)(right_edge - line_start - button_width - style.ItemSpacing.x, 0.0F);

        std::string overlay = downloading && known_size ?
            fmt::format("{} of {}", format_size(progress.received), format_size(progress.total)) :
            stage_text(progress.stage);

        ProgressBar(downloading ? fraction : 1.0F, ImVec2(bar_width, 0.0F), overlay.c_str());

        SameLine();

        BeginDisabled(!downloading);

        if (Button("Cancel", button_size)) {
            updater::cancel_install(iris->updates.installer);
        }

        EndDisabled();

        return;
    }

    if (has_changelog) {
        disclosure("Changelog", &changelog_open);

        SameLine();
    }

    switch (state) {
        case STATE_PROMPT: {
            SetCursorPosX(buttons_start(line_start, right_edge, button_width, 3));

            if (Button("Skip this version", button_size)) {
                iris->updates.skipped_version = manifest.version_text;

                open = false;
            }

            SameLine();

            if (Button("Remind me later", button_size)) {
                open = false;
            }

            SameLine();

            BeginDisabled(!blocker.empty());

            if (Button("Update", button_size)) {
                start_install();
            }

            EndDisabled();
        } break;

        case STATE_INSTALLED: {
            SetCursorPosX(buttons_start(line_start, right_edge, button_width, 2));

            if (Button("Restart later", button_size)) {
                open = false;
            }

            SameLine();

            if (Button("Restart now", button_size)) {
                restart();
            }
        } break;

        case STATE_FAILED: {
            SetCursorPosX(buttons_start(line_start, right_edge, button_width, 2));

            if (Button("Close", button_size)) {
                state = STATE_PROMPT;
                open = false;
            }

            SameLine();

            BeginDisabled(!blocker.empty());

            if (Button("Retry", button_size)) {
                start_install();
            }

            EndDisabled();
        } break;

        default: {
        } break;
    }
}

void Updater::on_render() {
    using namespace ImGui;

    refresh_blocker();

    const updater::Manifest& manifest = iris->updates.manifest;
    const ImGuiStyle& style = GetStyle();

    const int64_t current_date = updater::current_version_date();
    const int64_t behind = manifest.date - current_date;
    const bool has_dates = current_date && manifest.date;
    const bool has_changelog = !manifest.changelog.empty();

    if (BeginChild("##iconchild", ImVec2(100.0, 0.0), ImGuiChildFlags_AutoResizeY)) {
        Image((ImTextureID)(intptr_t)iris->ui.iris_icon.descriptor_set, ImVec2(100.0, 100.0));
    } EndChild();

    SameLine(0.0F, 16.0F);

    BeginGroup();

    TextUnformatted("A new version of Iris is available!");

    NewLine();

    Text("Current version: %s", format_version(STR(_IRIS_VERSION), current_date).c_str());
    Text("Latest version: %s", format_version(manifest.version_text, manifest.date).c_str());

    if (has_dates && behind > 0) {
        Text("Your version is %s behind.", format_age(behind).c_str());
    }

    NewLine();

    const float wrap_width = CalcTextSize("To see what's new, check the changelog below or visit the release page.").x;

    render_status(wrap_width);

    EndGroup();

    Spacing();

    ImVec2 window_pos = GetWindowPos();
    ImVec2 window_size = GetWindowSize();
    ImVec2 footer_pos = GetCursorScreenPos();

    footer_pos.y += FOOTER_GAP;

    ImDrawList* draw_list = GetWindowDrawList();

    PushClipRect(window_pos, ImVec2(window_pos.x + window_size.x, window_pos.y + window_size.y), false);

    draw_list->AddRectFilled(
        ImVec2(window_pos.x, footer_pos.y),
        ImVec2(window_pos.x + window_size.x, window_pos.y + window_size.y),
        footer_color()
    );

    draw_list->AddLine(
        ImVec2(window_pos.x, footer_pos.y),
        ImVec2(window_pos.x + window_size.x, footer_pos.y),
        GetColorU32(ImGuiCol_Border)
    );

    PopClipRect();

    SetCursorScreenPos(ImVec2(footer_pos.x, footer_pos.y + style.WindowPadding.y));

    const float label_width = CalcTextSize("Skip this version").x + style.FramePadding.x * 2.0F;
    const float button_width = (std::max)(label_width, BUTTON_MIN_WIDTH);

    render_footer(button_width, has_changelog);

    const bool show_changelog = has_changelog && changelog_open && state != STATE_INSTALLING;

    if (!show_changelog) {
        return;
    }

    changelog_table(iris, manifest.changelog);
}

}
