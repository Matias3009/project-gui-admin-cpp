// page_build.cpp -- the Build (flags) and Layout (directories) tabs.
#include "core/makefile_gen.hpp"
#include "core/strings.hpp"
#include "gui/pages.hpp"
#include "gui/popups.hpp"
#include "gui/widgets.hpp"

#include <imgui.h>

#include <cfloat>

namespace pgui {

namespace fs = std::filesystem;

namespace {

struct Preset {
    const char* name;
    const char* flags;
};

const Preset kWarningPresets[] = {
    {"Minimal", "-Wall"},
    {"Default", "-Wall -Wextra -Wpedantic -Wshadow"},
    {"Strict", "-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion -Wnull-dereference "
               "-Wdouble-promotion -Wformat=2"},
    {"Strict + -Werror", "-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion "
                         "-Wnull-dereference -Wdouble-promotion -Wformat=2 -Werror"},
};

const Preset kOptPresets[] = {
    {"Release with debug info (-O2 -g)", "-O2 -g"},
    {"Fast (-O3 -march=native)", "-O3 -march=native"},
    {"Small (-Os)", "-Os"},
    {"No optimization (-O0 -g)", "-O0 -g"},
    {"Link-time optimization (-O2 -flto)", "-O2 -g -flto"},
};

// (const char* id, const char* title, const Preset (&presets)[N], std::string& target)
// a drop-down that fills TARGET with the flags of the chosen preset; true when used
template <std::size_t N>
bool preset_combo(const char* id, const char* title, const Preset (&presets)[N], std::string& target)
{
    bool used = false;
    if (ImGui::BeginCombo(id, title)) {
        for (const auto& p : presets)
            if (ImGui::Selectable(p.name)) {
                target = p.flags;
                used = true;
            }
        ImGui::EndCombo();
    }
    return used;
}

} // namespace

// ---- BuildPage ------------------------------------------------------------

void BuildPage::load()
{
    const Project& p = ctx_.project;
    warnings_ = p.warnings;
    optimize_ = p.optimize;
    debug_optimize_ = p.debug_optimize;
    sanitizers_ = p.sanitizers;
    profile_optimize_ = p.profile_optimize;
    defines_ = p.defines;
    cppflags_ = p.cppflags;
    cflags_ = p.cflags;
    cxxflags_ = p.cxxflags;
    ldflags_ = p.ldflags;
    ldlibs_ = p.ldlibs;
    run_args_ = p.run_args;
    refresh_preview();
}

void BuildPage::store()
{
    Project& p = ctx_.project;
    p.warnings = trim(warnings_);
    p.optimize = trim(optimize_);
    p.debug_optimize = trim(debug_optimize_);
    p.sanitizers = trim(sanitizers_);
    p.profile_optimize = trim(profile_optimize_);
    p.defines = trim(defines_);
    p.cppflags = trim(cppflags_);
    p.cflags = trim(cflags_);
    p.cxxflags = trim(cxxflags_);
    p.ldflags = trim(ldflags_);
    p.ldlibs = trim(ldlibs_);
    p.run_args = trim(run_args_);
}

void BuildPage::refresh_preview()
{
    if (!ctx_.has_project()) return;
    // preview what Save would write, without touching the project
    Project saved = ctx_.project;
    store();
    std::vector<std::string> warnings;
    std::string text = generate_config_mk(ctx_.project, ctx_.catalog, &warnings);
    ctx_.project = saved;
    for (const auto& w : warnings) text = "# WARNING: " + w + "\n" + text;
    preview_ = text;
}

void BuildPage::draw()
{
    auto field = [this](const char* label, const char* id, std::string& value, const char* tip) {
        ui::label(label, tip);
        if (ui::input(id, value)) mark_dirty();
        ui::tip(tip);
    };

    ui::section("Compiling");
    if (ui::begin_form("compiling")) {
        field("Warnings", "##warn", warnings_, "WARN: applied to your sources, not to vendored code");
        field("Optimization", "##opt", optimize_, "OPT: flags of the normal build (make)");
        field("Defines", "##defines", defines_, "DEFINES: NAME or NAME=value, space separated (-D is added)");
        field("Extra CPPFLAGS", "##cppflags", cppflags_, "preprocessor flags, e.g. -I/opt/include");
        field("Extra CFLAGS", "##cflags", cflags_, "flags for C files only");
        field("Extra CXXFLAGS", "##cxxflags", cxxflags_, "flags for C++ files only");
        ui::end_form();
    }
    ui::ButtonRow presets;
    float w = ImGui::GetFontSize() * 13;
    presets.next(w);
    ImGui::SetNextItemWidth(w);
    if (preset_combo("##wpreset", "Warning preset...", kWarningPresets, warnings_)) mark_dirty();
    presets.next(w);
    ImGui::SetNextItemWidth(w);
    if (preset_combo("##opreset", "Optimization preset...", kOptPresets, optimize_)) mark_dirty();

    ui::section("Linking and running");
    if (ui::begin_form("linking")) {
        field("Extra LDFLAGS", "##ldflags", ldflags_, "linker flags, e.g. -L/opt/lib -Wl,--as-needed");
        field("Extra LDLIBS", "##ldlibs", ldlibs_, "libraries not in the catalog, e.g. -lfoo");
        field("Run arguments", "##run_args", run_args_, "RUN_ARGS: passed to the program by `make run`");
        ui::end_form();
    }

    ui::section("Build variants");
    if (ui::begin_form("variants")) {
        field("make debug: flags", "##debug_opt", debug_optimize_, "DEBUG_OPT, e.g. -O0 -g3");
        field("make debug: sanitizers", "##san", sanitizers_,
              "comma list for -fsanitize=: address,undefined,leak  (thread excludes address)");
        field("make profile: flags", "##profile_opt", profile_optimize_,
              "PROFILE_OPT: keep -fno-omit-frame-pointer for usable perf call stacks");
        ui::end_form();
    }

    ui::section("Preview of .pgui/config.mk");
    ImGui::PushFont(ui::fonts().mono, 0.0f);
    ImGui::InputTextMultiline("##preview", preview_.data(), preview_.size() + 1,
                              ImVec2(-FLT_MIN, std::max(ImGui::GetTextLineHeight() * 14,
                                                        ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeightWithSpacing())),
                              ImGuiInputTextFlags_ReadOnly);
    ImGui::PopFont();
    if (ImGui::Button("Update preview")) refresh_preview();
}

// ---- LayoutPage -----------------------------------------------------------

void LayoutPage::load()
{
    const Project& p = ctx_.project;
    src_ = p.src_dir;
    include_ = p.include_dir;
    build_ = p.build_dir;
    bin_ = p.bin_dir;
    lib_ = p.lib_dir;
    examples_ = p.examples_dir;
    tests_ = p.tests_dir;
    extra_ = p.extra_dirs;
    include_extra_ = p.include_dirs;
    extra_sel_ = include_sel_ = -1;
}

void LayoutPage::store()
{
    Project& p = ctx_.project;
    auto dir = [](const std::string& value, const char* def) {
        std::string v = trim(value);
        while (v.size() > 1 && v.back() == '/') v.pop_back();
        return v.empty() ? std::string(def) : v;
    };
    p.src_dir = dir(src_, "src");
    p.include_dir = trim(include_);
    p.build_dir = dir(build_, "build");
    p.bin_dir = dir(bin_, "bin");
    p.lib_dir = dir(lib_, "lib");
    p.examples_dir = trim(examples_);
    p.tests_dir = trim(tests_);
    p.extra_dirs = extra_;
    p.include_dirs = include_extra_;
}

void LayoutPage::draw_list(const char* id, std::vector<std::string>& list, int& selected, const char* prompt)
{
    ImGui::PushID(id);
    if (ImGui::BeginListBox("##list", ImVec2(-FLT_MIN, ImGui::GetTextLineHeightWithSpacing() * 4.5f))) {
        for (std::size_t i = 0; i < list.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::Selectable(list[i].c_str(), selected == static_cast<int>(i))) selected = static_cast<int>(i);
            ImGui::PopID();
        }
        ImGui::EndListBox();
    }
    if (ImGui::Button("Add...")) {
        std::vector<std::string>* target = &list;
        ui::prompt("Add directory", prompt, "", [this, target](const std::string& v) {
            if (!v.empty() && !contains(*target, v)) {
                target->push_back(v);
                mark_dirty();
            }
        });
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(selected < 0 || static_cast<std::size_t>(selected) >= list.size());
    if (ImGui::Button("Remove")) {
        list.erase(list.begin() + selected);
        selected = -1;
        mark_dirty();
    }
    ImGui::EndDisabled();
    ImGui::PopID();
}

void LayoutPage::draw()
{
    ui::section("Directories (relative to the project root)");
    if (ui::begin_form("dirs")) {
        auto field = [this](const char* label, const char* id, std::string& value, const char* tip) {
            ui::label(label, tip);
            if (ui::input(id, value)) mark_dirty();
            ui::tip(tip);
        };
        field("Sources", "##src", src_, "every .c/.cpp/.cc/.cxx below it is compiled (subdirectories too)");
        field("Public headers", "##include", include_, "added with -I");
        field("Objects", "##build", build_, "object and dependency files (removed by make clean)");
        field("Programs", "##bin", bin_, "executables (removed by make clean)");
        field("Libraries", "##lib", lib_, "lib*.a / lib*.so for library projects");
        field("Examples", "##examples", examples_,
              "library projects: each file becomes a program linked with the library");
        field("Tests", "##tests", tests_, "make test: each file becomes a test program (exit 0 = pass)");
        ui::end_form();
    }

    ui::section("Extra directories (created and kept)");
    draw_list("extra", extra_, extra_sel_, "Directory to create, e.g. docs, assets, scripts, third_party");
    ui::section("Extra include directories (-I)");
    draw_list("include_extra", include_extra_, include_sel_, "Include directory, e.g. src/internal or /opt/foo/include");

    ImGui::Spacing();
    if (ImGui::Button("Create missing directories now")) {
        store();
        std::error_code ec;
        int n = 0;
        for (const auto& d : ctx_.project.standard_dirs()) {
            if (!fs::exists(ctx_.project.root / d, ec)) {
                fs::create_directories(ctx_.project.root / d, ec);
                ctx_.log("created " + d + "/");
                ++n;
            }
        }
        if (n == 0) ctx_.log("all directories exist");
    }
}

} // namespace pgui
