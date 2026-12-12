// widgets.cpp -- shared Dear ImGui building blocks.
#include "gui/widgets.hpp"

#include "core/process.hpp"
#include "core/strings.hpp"

#include <imgui_stdlib.h>

#include <algorithm>
#include <cfloat>
#include <filesystem>

namespace pgui::ui {

namespace fs = std::filesystem;

// ---- fonts ------------------------------------------------------------------

Fonts& fonts()
{
    static Fonts f;
    return f;
}

namespace {

// the file fontconfig picks for PATTERN, when ImGui can read it
std::string font_file(const std::string& pattern)
{
    if (!find_executable("fc-match")) return {};
    ProcessResult r = run_command("fc-match -f '%{file}' " + shell_quote(pattern));
    std::string file = trim(r.output);
    if (!r.ok() || file.empty()) return {};
    std::string ext = fs::path(file).extension().string();
    for (auto& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (ext != ".ttf" && ext != ".otf" && ext != ".ttc") return {};
    std::error_code ec;
    return fs::is_regular_file(file, ec) ? file : std::string();
}

ImFont* add_font(const std::string& pattern)
{
    std::string file = font_file(pattern);
    if (file.empty()) return nullptr;
    return ImGui::GetIO().Fonts->AddFontFromFileTTF(file.c_str());
}

} // namespace

void load_fonts()
{
    Fonts& f = fonts();
    // the first font added is ImGui's default
    f.regular = add_font("sans-serif");
    if (!f.regular) f.regular = ImGui::GetIO().Fonts->AddFontDefaultVector();
    f.bold = add_font("sans-serif:bold");
    if (!f.bold) f.bold = f.regular;
    f.mono = add_font("monospace");
    if (!f.mono) f.mono = f.regular;
}

// ---- text -------------------------------------------------------------------

void tip(const char* text)
{
    if (!text || !*text || !ImGui::BeginItemTooltip()) return;
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 32);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

void hint(const std::string& text)
{
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    text_wrapped(text);
    ImGui::PopStyleColor();
}

void text_wrapped(const std::string& text, const ImVec4* colour)
{
    if (colour) ImGui::PushStyleColor(ImGuiCol_Text, *colour);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(text.c_str(), text.c_str() + text.size());
    ImGui::PopTextWrapPos();
    if (colour) ImGui::PopStyleColor();
}

void heading(const std::string& text, float scale)
{
    ImGui::PushFont(fonts().bold, ImGui::GetStyle().FontSizeBase * scale);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopFont();
}

void section(const char* title)
{
    ImGui::Spacing();
    ImGui::PushFont(fonts().bold, 0.0f);
    ImGui::SeparatorText(title);
    ImGui::PopFont();
}

// ---- forms ------------------------------------------------------------------

bool begin_form(const char* id)
{
    if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_None)) return false;
    ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
    return true;
}

void end_form() { ImGui::EndTable(); }

void label(const char* text, const char* tip)
{
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(text);
    if (tip) ui::tip(tip);
    ImGui::TableSetColumnIndex(1);
}

bool input(const char* id, std::string& value, const char* hint_text, ImGuiInputTextFlags flags)
{
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (hint_text) return ImGui::InputTextWithHint(id, hint_text, &value, flags);
    return ImGui::InputText(id, &value, flags);
}

bool input_multiline(const char* id, std::string& value, float height, ImGuiInputTextFlags flags)
{
    if (height <= 0) height = ImGui::GetTextLineHeight() * 4 + ImGui::GetStyle().FramePadding.y * 2;
    return ImGui::InputTextMultiline(id, &value, ImVec2(-FLT_MIN, height), flags);
}

bool combo(const char* id, int& selected, const std::vector<std::string>& items)
{
    ImGui::SetNextItemWidth(-FLT_MIN);
    const char* preview = selected >= 0 && static_cast<std::size_t>(selected) < items.size()
                              ? items[static_cast<std::size_t>(selected)].c_str()
                              : "";
    bool changed = false;
    if (ImGui::BeginCombo(id, preview)) {
        for (std::size_t i = 0; i < items.size(); ++i) {
            bool is = static_cast<int>(i) == selected;
            if (ImGui::Selectable(items[i].c_str(), is)) {
                changed = !is;
                selected = static_cast<int>(i);
            }
            if (is) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    return changed;
}

bool combo_input(const char* id, std::string& value, const std::vector<std::string>& choices)
{
    ImGui::PushID(id);
    const float button = ImGui::GetFrameHeight();
    const float width = std::max(40.0f, ImGui::GetContentRegionAvail().x - button);
    ImGui::SetNextItemWidth(width);
    bool changed = ImGui::InputText("##text", &value);
    const ImVec2 below(ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y);
    ImGui::SameLine(0, 0);
    if (ImGui::ArrowButton("##choices", ImGuiDir_Down)) ImGui::OpenPopup("choices");
    ImGui::SetNextWindowPos(below);
    ImGui::SetNextWindowSizeConstraints(ImVec2(width + button, 0), ImVec2(FLT_MAX, ImGui::GetFontSize() * 20));
    if (ImGui::BeginPopup("choices")) {
        for (const auto& c : choices)
            if (ImGui::Selectable(c.c_str(), c == value)) {
                value = c;
                changed = true;
            }
        if (choices.empty()) ImGui::TextDisabled("(nothing to choose)");
        ImGui::EndPopup();
    }
    ImGui::PopID();
    return changed;
}

bool button(const char* text, const char* tip)
{
    bool pressed = ImGui::Button(text);
    if (tip) ui::tip(tip);
    return pressed;
}

void ButtonRow::next(float width)
{
    if (first_) {
        first_ = false;
        return;
    }
    float right = ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + width;
    ImGui::SameLine();
    // after SameLine() the cursor plus what is available is the line's right edge
    float line_end = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    if (right > line_end) ImGui::NewLine();
}

bool ButtonRow::button(const char* text, const char* tip, bool enabled)
{
    ImVec2 size = ImGui::CalcTextSize(text, nullptr, true);
    next(size.x + ImGui::GetStyle().FramePadding.x * 2);
    ImGui::BeginDisabled(!enabled);
    bool pressed = ImGui::Button(text);
    ImGui::EndDisabled();
    if (tip) ui::tip(tip);
    return pressed;
}

// ---- splitters --------------------------------------------------------------

bool splitter(const char* id, float& size, float min, float max, bool vertical, float sign)
{
    const float thick = std::max(4.0f, ImGui::GetFontSize() * 0.35f);
    ImVec2 avail = ImGui::GetContentRegionAvail();
    ImVec2 sz = vertical ? ImVec2(thick, std::max(avail.y, 1.0f)) : ImVec2(std::max(avail.x, 1.0f), thick);
    ImGui::InvisibleButton(id, sz);
    bool active = ImGui::IsItemActive();
    bool hovered = ImGui::IsItemHovered();
    if (active || hovered) ImGui::SetMouseCursor(vertical ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS);
    if (active) {
        const ImVec2 d = ImGui::GetIO().MouseDelta;
        size += (vertical ? d.x : d.y) * sign;
    }
    if (max < min) max = min;
    size = std::min(std::max(size, min), max);

    ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    ImU32 col = ImGui::GetColorU32(active ? ImGuiCol_SeparatorActive
                                          : hovered ? ImGuiCol_SeparatorHovered : ImGuiCol_Separator);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (vertical) {
        float x = (a.x + b.x) / 2;
        dl->AddLine(ImVec2(x, a.y), ImVec2(x, b.y), col, active || hovered ? 2.0f : 1.0f);
    } else {
        float y = (a.y + b.y) / 2;
        dl->AddLine(ImVec2(a.x, y), ImVec2(b.x, y), col, active || hovered ? 2.0f : 1.0f);
    }
    return active;
}

// ---- run targets ------------------------------------------------------------

int find_target(const std::vector<RunTarget>& targets, const std::string& keep)
{
    for (std::size_t i = 0; i < targets.size(); ++i)
        if (targets[i].program == keep) return static_cast<int>(i);
    return 0;
}

bool target_combo(const char* id, const std::vector<RunTarget>& targets, int& selected)
{
    if (targets.empty()) {
        int none = 0;
        ImGui::BeginDisabled();
        combo(id, none, {"(nothing to run: no executable or examples)"});
        ImGui::EndDisabled();
        return false;
    }
    std::vector<std::string> labels;
    for (const auto& t : targets)
        labels.push_back(t.label + (!t.exists ? "  [not built]" : t.stale ? "  [older than the sources]" : ""));
    return combo(id, selected, labels);
}

} // namespace pgui::ui
