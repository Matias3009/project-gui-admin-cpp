// theme.cpp -- built-in themes, theme sheets and the theme editor window.
#include "gui/theme.hpp"

#include "core/ini.hpp"
#include "core/paths.hpp"
#include "core/settings.hpp"
#include "core/strings.hpp"
#include "gui/widgets.hpp"

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <cstdio>

namespace pgui::ui {

namespace fs = std::filesystem;

namespace {

float g_scale = 1.0f;
std::string g_current = "dark";

const char* const kBuiltin[] = {"dark", "light", "classic"};

// the ImGuiStyle values a sheet may set (all are scaled by the DPI factor
// except the alphas)
struct FloatField {
    const char* name;
    float ImGuiStyle::*member;
    bool scaled;
};
struct VecField {
    const char* name;
    ImVec2 ImGuiStyle::*member;
};

const FloatField kFloats[] = {
    {"Alpha", &ImGuiStyle::Alpha, false},
    {"DisabledAlpha", &ImGuiStyle::DisabledAlpha, false},
    {"WindowRounding", &ImGuiStyle::WindowRounding, true},
    {"WindowBorderSize", &ImGuiStyle::WindowBorderSize, true},
    {"ChildRounding", &ImGuiStyle::ChildRounding, true},
    {"ChildBorderSize", &ImGuiStyle::ChildBorderSize, true},
    {"PopupRounding", &ImGuiStyle::PopupRounding, true},
    {"PopupBorderSize", &ImGuiStyle::PopupBorderSize, true},
    {"FrameRounding", &ImGuiStyle::FrameRounding, true},
    {"FrameBorderSize", &ImGuiStyle::FrameBorderSize, true},
    {"IndentSpacing", &ImGuiStyle::IndentSpacing, true},
    {"ScrollbarSize", &ImGuiStyle::ScrollbarSize, true},
    {"ScrollbarRounding", &ImGuiStyle::ScrollbarRounding, true},
    {"GrabMinSize", &ImGuiStyle::GrabMinSize, true},
    {"GrabRounding", &ImGuiStyle::GrabRounding, true},
    {"TabRounding", &ImGuiStyle::TabRounding, true},
    {"TabBorderSize", &ImGuiStyle::TabBorderSize, true},
    {"SeparatorTextBorderSize", &ImGuiStyle::SeparatorTextBorderSize, true},
};

const VecField kVecs[] = {
    {"WindowPadding", &ImGuiStyle::WindowPadding},
    {"FramePadding", &ImGuiStyle::FramePadding},
    {"ItemSpacing", &ImGuiStyle::ItemSpacing},
    {"ItemInnerSpacing", &ImGuiStyle::ItemInnerSpacing},
    {"CellPadding", &ImGuiStyle::CellPadding},
};

bool is_builtin(const std::string& name)
{
    return std::find(std::begin(kBuiltin), std::end(kBuiltin), name) != std::end(kBuiltin);
}

// a built-in theme, unscaled: ImGui's colours, softer corners
ImGuiStyle builtin(const std::string& name)
{
    ImGuiStyle s;
    if (name == "light") ImGui::StyleColorsLight(&s);
    else if (name == "classic") ImGui::StyleColorsClassic(&s);
    else ImGui::StyleColorsDark(&s);
    s.WindowRounding = 6;
    s.ChildRounding = 4;
    s.FrameRounding = 4;
    s.PopupRounding = 4;
    s.GrabRounding = 4;
    s.TabRounding = 4;
    s.ScrollbarRounding = 6;
    s.FramePadding = ImVec2(6, 4);
    s.ItemSpacing = ImVec2(8, 5);
    return s;
}

bool parse_colour(const std::string& text, ImVec4& out)
{
    std::string t = trim(text);
    if (!t.empty() && t[0] == '#') t.erase(0, 1);
    if (t.size() != 6 && t.size() != 8) return false;
    unsigned v[4] = {0, 0, 0, 255};
    for (std::size_t i = 0; i < t.size() / 2; ++i)
        if (std::sscanf(t.substr(i * 2, 2).c_str(), "%2x", &v[i]) != 1) return false;
    out = ImVec4(v[0] / 255.0f, v[1] / 255.0f, v[2] / 255.0f, v[3] / 255.0f);
    return true;
}

std::string colour_text(const ImVec4& c)
{
    auto b = [](float f) { return static_cast<unsigned>(std::clamp(f, 0.0f, 1.0f) * 255.0f + 0.5f); };
    char buf[16];
    std::snprintf(buf, sizeof buf, "#%02X%02X%02X%02X", b(c.x), b(c.y), b(c.z), b(c.w));
    return buf;
}

std::string number(float f)
{
    char buf[32];
    std::snprintf(buf, sizeof buf, "%g", static_cast<double>(f));
    return buf;
}

// the directories holding sheets, lowest priority first
std::vector<fs::path> sheet_dirs() { return {data_dir() / "themes", user_themes_dir()}; }

// the status colours follow the background
void set_status_colours(bool dark)
{
    if (dark) {
        kError = ImVec4(0.93f, 0.42f, 0.40f, 1);
        kWarning = ImVec4(0.95f, 0.66f, 0.28f, 1);
        kOk = ImVec4(0.46f, 0.80f, 0.52f, 1);
        kCommand = ImVec4(0.52f, 0.66f, 0.96f, 1);
        kLaunch = ImVec4(0.66f, 0.62f, 0.90f, 1);
    } else {
        kError = ImVec4(0.75f, 0.13f, 0.13f, 1);
        kWarning = ImVec4(0.70f, 0.40f, 0.00f, 1);
        kOk = ImVec4(0.10f, 0.50f, 0.22f, 1);
        kCommand = ImVec4(0.20f, 0.33f, 0.70f, 1);
        kLaunch = ImVec4(0.38f, 0.30f, 0.65f, 1);
    }
}

} // namespace

void set_ui_scale(float scale) { g_scale = scale > 0 ? scale : 1.0f; }

fs::path user_themes_dir() { return config_dir() / "themes"; }

std::vector<std::string> theme_names()
{
    std::vector<std::string> names(std::begin(kBuiltin), std::end(kBuiltin));
    std::vector<std::string> sheets;
    for (const auto& dir : sheet_dirs()) {
        std::error_code ec;
        for (const auto& e : fs::directory_iterator(dir, ec))
            if (e.path().extension() == ".ini") add_unique(sheets, e.path().stem().string());
    }
    std::sort(sheets.begin(), sheets.end());
    for (const auto& s : sheets) add_unique(names, s);
    return names;
}

fs::path theme_file(const std::string& name)
{
    auto dirs = sheet_dirs();
    for (auto it = dirs.rbegin(); it != dirs.rend(); ++it) {
        fs::path f = *it / (name + ".ini");
        std::error_code ec;
        if (fs::is_regular_file(f, ec)) return f;
    }
    return {};
}

bool apply_theme(const std::string& name)
{
    bool ok = true;
    ImGuiStyle style;
    fs::path file = theme_file(name);
    if (!file.empty()) {
        // a sheet (also when it has a built-in name: yours wins)
        auto ini = Ini::load(file);
        style = builtin(ini ? ini->get("theme", "base", "dark") : "dark");
        if (ini) {
            for (const auto& f : kFloats)
                if (ini->has("style", f.name)) {
                    try {
                        style.*f.member = std::stof(ini->get("style", f.name));
                    } catch (...) {
                    }
                }
            for (const auto& v : kVecs)
                if (ini->has("style", v.name)) {
                    auto w = split_words(ini->get("style", v.name));
                    try {
                        if (w.size() == 2) style.*v.member = ImVec2(std::stof(w[0]), std::stof(w[1]));
                    } catch (...) {
                    }
                }
            for (int i = 0; i < ImGuiCol_COUNT; ++i) {
                const char* cname = ImGui::GetStyleColorName(i);
                if (ini->has("colors", cname)) parse_colour(ini->get("colors", cname), style.Colors[i]);
            }
        } else {
            ok = false;
        }
    } else if (is_builtin(name)) {
        style = builtin(name);
    } else {
        style = builtin("dark");
        ok = false;
    }
    g_current = ok ? name : "dark";
    ImGuiStyle& s = ImGui::GetStyle();
    float font_base = s.FontSizeBase;
    s = style;
    s.ScaleAllSizes(g_scale);
    s.FontSizeBase = font_base;
    s.FontScaleDpi = g_scale;
    set_status_colours(theme_is_dark());
    return ok;
}

bool theme_is_dark()
{
    const ImVec4& c = ImGui::GetStyle().Colors[ImGuiCol_WindowBg];
    return 0.299f * c.x + 0.587f * c.y + 0.114f * c.z < 0.5f;
}

bool save_theme(const std::string& name, std::string* error)
{
    std::string n = slugify(trim(name));
    if (n.empty()) {
        if (error) *error = "Give the theme a name.";
        return false;
    }
    const ImGuiStyle& s = ImGui::GetStyle();
    Ini ini;
    ini.set("theme", "base", theme_is_dark() ? "dark" : "light");
    for (const auto& f : kFloats) ini.set("style", f.name, number(s.*f.member / (f.scaled ? g_scale : 1.0f)));
    for (const auto& v : kVecs)
        ini.set("style", v.name, number((s.*v.member).x / g_scale) + " " + number((s.*v.member).y / g_scale));
    for (int i = 0; i < ImGuiCol_COUNT; ++i) ini.set("colors", ImGui::GetStyleColorName(i), colour_text(s.Colors[i]));
    std::error_code ec;
    fs::create_directories(user_themes_dir(), ec);
    fs::path file = user_themes_dir() / (n + ".ini");
    if (!ini.save(file)) {
        if (error) *error = "Could not write " + file.string();
        return false;
    }
    g_current = n;
    return true;
}

void draw_theme_editor(bool* open, Settings& settings)
{
    if (!*open) return;
    static std::string name, status;
    static bool status_error = false;
    if (name.empty()) name = is_builtin(g_current) ? "my-theme" : g_current;
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 34, ImGui::GetFontSize() * 40), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Edit theme", open)) {
        ImGui::End();
        return;
    }
    ui::text_wrapped("Changes show at once. Save them as a theme sheet (an INI file you can also edit by hand); "
                     "it is then listed in View > Theme.");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
    ImGui::InputText("Sheet name", &name);
    ImGui::SameLine();
    if (ImGui::Button("Save")) {
        std::string err;
        if (save_theme(name, &err)) {
            settings.theme = slugify(trim(name));
            settings.save();
            status = "Saved " + (user_themes_dir() / (settings.theme + ".ini")).string();
            status_error = false;
        } else {
            status = err;
            status_error = true;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Revert")) apply_theme(settings.theme);
    ui::tip("Back to the theme chosen in View > Theme");
    if (!status.empty()) ui::text_wrapped(status, status_error ? &kError : &kOk);
    ImGui::Separator();
    ImGui::ShowStyleEditor();
    ImGui::End();
}

} // namespace pgui::ui
