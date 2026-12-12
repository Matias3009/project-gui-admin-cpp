// dialogs.cpp -- New Project and Settings dialogs.
#include "gui/dialogs.hpp"

#include "core/editor.hpp"
#include "core/process.hpp"
#include "core/strings.hpp"
#include "gui/popups.hpp"
#include "gui/widgets.hpp"

#include <imgui.h>
#include <imgui_stdlib.h>

#include <cfloat>

namespace pgui {

namespace fs = std::filesystem;

namespace {

const std::vector<std::string> kToolchains = {"GCC (gcc / g++)", "Clang (clang / clang++)"};

// (const char* title, float w, float h) centres the next window at W x H
// font sizes, shrunk to the main window
void place_dialog(float w, float h)
{
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    float fs = ImGui::GetFontSize();
    ImVec2 size(std::min(w * fs, vp->WorkSize.x * 0.95f), std::min(h * fs, vp->WorkSize.y * 0.95f));
    ImGui::SetNextWindowSize(size, ImGuiCond_Appearing);
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
}

// OK and Cancel at the bottom right; returns 1 for OK, -1 for Cancel, 0 otherwise
int ok_cancel(bool ok_enabled = true)
{
    const float bw = ImGui::GetFontSize() * 6;
    float x = ImGui::GetContentRegionAvail().x - bw * 2 - ImGui::GetStyle().ItemSpacing.x;
    if (x > 0) ImGui::SetCursorPosX(ImGui::GetCursorPosX() + x);
    int r = 0;
    ImGui::BeginDisabled(!ok_enabled);
    if (ImGui::Button("OK", ImVec2(bw, 0))) r = 1;
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(bw, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) r = -1;
    return r;
}

} // namespace

// ---- NewProjectDialog -----------------------------------------------------

void NewProjectDialog::open(std::function<void(const CreateOptions&)> done)
{
    done_ = std::move(done);
    name_ = "my-project";
    description_.clear();
    location_ = ctx_.settings.projects_dir;
    blank_ = true;
    template_ = 0;
    language_ = 1;
    kind_ = 0;
    standard_ = "c++20";
    toolchain_ = ctx_.settings.default_toolchain == "clang" ? 1 : 0;
    libraries_.assign(ctx_.catalog.all().size(), false);
    library_filter_.clear();
    git_ = minidoc_ = sample_ = true;
    bundle_ = false;
    error_.clear();
    open_ = focus_name_ = true;
}

CreateOptions NewProjectDialog::options() const
{
    CreateOptions o;
    o.name = trim(name_);
    o.description = trim(description_);
    o.dir = fs::path(trim(location_)) / slugify(o.name);
    o.toolchain = toolchain_ == 1 ? Toolchain::Clang : Toolchain::Gcc;
    if (!blank_ && template_ >= 0 && static_cast<std::size_t>(template_) < ctx_.templates.size())
        o.tmpl = &ctx_.templates[static_cast<std::size_t>(template_)];
    o.language = language_ == 0 ? Language::C : Language::Cxx;
    o.kind = static_cast<TargetKind>(std::max(0, kind_));
    std::string std = trim(standard_);
    if (o.language == Language::C) o.c_std = std.empty() ? "c17" : std;
    else o.cxx_std = std.empty() ? "c++20" : std;
    auto all = ctx_.catalog.all();
    for (std::size_t i = 0; i < all.size() && i < libraries_.size(); ++i)
        if (libraries_[i]) o.libraries.push_back(all[i]->id);
    o.git_init = git_;
    o.minidoc = minidoc_;
    o.sample_code = sample_;
    o.bundle_libraries = bundle_;
    return o;
}

std::string NewProjectDialog::problem() const
{
    CreateOptions o = options();
    if (o.name.empty()) return "Give the project a name.";
    if (trim(location_).empty()) return "Choose where to create it.";
    if (!blank_ && !o.tmpl) return "Pick a template.";
    std::error_code ec;
    if (fs::exists(o.dir, ec) && !fs::is_empty(o.dir, ec)) return o.dir.string() + " already exists and is not empty.";
    return {};
}

void NewProjectDialog::draw()
{
    const char* title = "New project###new_project";
    if (open_) {
        ImGui::OpenPopup(title);
        open_ = false;
    }
    place_dialog(60, 42);
    if (!ImGui::BeginPopupModal(title, nullptr)) return;

    // name and place
    if (ui::begin_form("where")) {
        ui::label("Name");
        if (focus_name_) {
            ImGui::SetKeyboardFocusHere();
            focus_name_ = false;
        }
        ui::input("##name", name_);
        ui::label("Description");
        ui::input("##description", description_);
        ui::label("Create in");
        float browse = ImGui::CalcTextSize("Browse...").x + ImGui::GetStyle().FramePadding.x * 2;
        ImGui::SetNextItemWidth(std::max(60.0f, ImGui::GetContentRegionAvail().x - browse - ImGui::GetStyle().ItemSpacing.x));
        ImGui::InputText("##location", &location_);
        ImGui::SameLine();
        if (ImGui::Button("Browse..."))
            ui::pick_folder("Parent directory", location_, [this](const std::string& dir) { location_ = dir; });
        ui::label("");
        ui::hint("-> " + (fs::path(trim(location_)) / slugify(trim(name_))).string());
        ui::label("Toolchain");
        ui::combo("##toolchain", toolchain_, kToolchains);
        ui::end_form();
    }

    // start from (left) and libraries (right)
    const float footer = ImGui::GetFrameHeightWithSpacing() * 3.6f;
    const float h = std::max(ImGui::GetFontSize() * 8, ImGui::GetContentRegionAvail().y - footer);
    if (ImGui::BeginTable("middle", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV, ImVec2(0, h))) {
        ImGui::TableSetupColumn("start", ImGuiTableColumnFlags_WidthStretch, 3);
        ImGui::TableSetupColumn("libs", ImGuiTableColumnFlags_WidthStretch, 2);
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::BeginChild("start", ImVec2(0, h));
        ui::section("Start from");
        if (ImGui::RadioButton("Blank project", blank_)) blank_ = true;
        ImGui::BeginDisabled(!blank_);
        ImGui::Indent();
        if (ui::begin_form("blank")) {
            ui::label("Language");
            if (ui::combo("##language", language_, {"C", "C++"})) standard_ = language_ == 0 ? "c17" : "c++20";
            ui::label("Builds");
            ui::combo("##kind", kind_, {"Executable", "Static library", "Shared library", "Library (static + shared)"});
            ui::label("Standard");
            ui::combo_input("standard", standard_,
                            language_ == 0 ? std::vector<std::string>{"c99", "c11", "c17", "c23", "gnu17"}
                                           : std::vector<std::string>{"c++17", "c++20", "c++23", "c++26", "gnu++20"});
            ui::end_form();
        }
        ImGui::Unindent();
        ImGui::EndDisabled();
        if (ImGui::RadioButton("Template", !blank_)) blank_ = false;
        ImGui::Indent();
        float info_h = ImGui::GetTextLineHeightWithSpacing() * 4;
        if (ImGui::BeginListBox("##templates",
                                ImVec2(-FLT_MIN, std::max(ImGui::GetFontSize() * 4, ImGui::GetContentRegionAvail().y - info_h)))) {
            for (std::size_t i = 0; i < ctx_.templates.size(); ++i) {
                const auto& t = ctx_.templates[i];
                std::string label = t.name + "   (" + to_string(t.language) + ", " + t.category + ")";
                ImGui::PushID(static_cast<int>(i));
                if (ImGui::Selectable(label.c_str(), !blank_ && template_ == static_cast<int>(i))) {
                    template_ = static_cast<int>(i);
                    blank_ = false;
                }
                ImGui::PopID();
            }
            ImGui::EndListBox();
        }
        if (!blank_ && template_ >= 0 && static_cast<std::size_t>(template_) < ctx_.templates.size()) {
            const Template& t = ctx_.templates[static_cast<std::size_t>(template_)];
            std::string info = t.description;
            if (auto libs = t.libraries(); !libs.empty()) info += "\nLibraries: " + join(libs);
            ui::hint(info);
        }
        ImGui::Unindent();
        ImGui::EndChild();

        ImGui::TableSetColumnIndex(1);
        ImGui::BeginChild("libraries", ImVec2(0, h));
        ui::section("Libraries (more in the Libraries tab later)");
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##filter", "Filter", &library_filter_);
        std::string filter = trim(library_filter_);
        for (auto& c : filter) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (ImGui::BeginListBox("##libraries", ImVec2(-FLT_MIN, -FLT_MIN))) {
            auto all = ctx_.catalog.all();
            for (std::size_t i = 0; i < all.size() && i < libraries_.size(); ++i) {
                const Library* lib = all[i];
                if (!filter.empty()) {
                    std::string hay = lib->id + " " + lib->name + " " + lib->category;
                    for (auto& c : hay) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                    if (hay.find(filter) == std::string::npos) continue;
                }
                Availability a = ctx_.catalog.check(*lib, {});
                std::string label = lib->name + (a.ok ? "" : "  (missing)");
                bool on = libraries_[i];
                ImGui::PushID(static_cast<int>(i));
                if (ImGui::Checkbox(label.c_str(), &on)) libraries_[i] = on;
                if (!lib->description.empty()) ui::tip(lib->description);
                ImGui::PopID();
            }
            ImGui::EndListBox();
        }
        ImGui::EndChild();
        ImGui::EndTable();
    }

    // options
    ImGui::Checkbox("git init + first commit", &git_);
    ImGui::SameLine();
    ImGui::Checkbox("minidoc (tools/minidoc.el, make docs)", &minidoc_);
    ImGui::SameLine();
    ImGui::BeginDisabled(!blank_);
    ImGui::Checkbox("hello-world source (blank projects)", &sample_);
    ImGui::EndDisabled();
    ImGui::Checkbox("Bundle the git libraries into the project", &bundle_);
    ui::tip("Libraries fetched from git (ImGui, stb, doctest...) are cloned now and become part of "
                          "the project (committed with it, without their .git), instead of being git-ignored "
                          "clones that `make deps` fetches on each checkout.");

    std::string why = problem();
    if (!why.empty()) ui::text_wrapped(why, &ui::kWarning);
    int r = ok_cancel(why.empty());
    if (r != 0) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    if (r == 1 && done_) done_(options());
}

// ---- SettingsDialog -------------------------------------------------------

void SettingsDialog::open(std::function<void()> done)
{
    done_ = std::move(done);
    preset_ = 0;
    for (std::size_t i = 0; i < editor_presets().size(); ++i)
        if (editor_presets()[i].id == settings_.editor_preset) preset_ = static_cast<int>(i);
    editor_ = settings_.editor;
    editor_line_ = settings_.editor_line;
    editor_terminal_ = settings_.editor_terminal;
    terminal_ = settings_.terminal;
    frontend_ = settings_.debug_frontend == "emacs" ? 1 : 0;
    toolchain_ = settings_.default_toolchain == "clang" ? 1 : 0;
    projects_dir_ = settings_.projects_dir;
    template_dirs_ = join(settings_.template_dirs, ":");
    open_ = true;
}

void SettingsDialog::draw()
{
    const char* title = "Settings###settings";
    if (open_) {
        ImGui::OpenPopup(title);
        open_ = false;
    }
    place_dialog(40, 30);
    if (!ImGui::BeginPopupModal(title, nullptr)) return;
    ImGui::BeginChild("fields", ImVec2(0, -ImGui::GetFrameHeightWithSpacing() * 1.4f));

    // the code editor: a preset fills the two commands, which stay editable
    ui::section("Code editor");
    if (ui::begin_form("editor")) {
        ui::label("Editor");
        std::vector<std::string> names;
        for (const auto& p : editor_presets()) {
            bool installed = p.exe.empty() || find_executable(p.exe).has_value();
            names.push_back(p.name + (installed ? "" : "  (not installed)"));
        }
        if (ui::combo("##preset", preset_, names)) {
            const auto& p = editor_presets()[static_cast<std::size_t>(preset_)];
            if (p.id != "custom") {
                editor_ = p.open;
                editor_line_ = p.open_line;
                editor_terminal_ = p.terminal;
            }
        }
        // typing a command makes it a custom one
        ui::label("Open file");
        if (ui::input("##editor", editor_, "{file} = the file")) preset_ = static_cast<int>(editor_presets().size()) - 1;
        ui::label("Open at line");
        if (ui::input("##editor_line", editor_line_, "{file}, {line}"))
            preset_ = static_cast<int>(editor_presets().size()) - 1;
        ui::label("");
        ImGui::Checkbox("Runs in a terminal window (vim, nano...)", &editor_terminal_);
        ui::end_form();
    }
    ui::hint("Used for double-clicks in the file tree and the function graph. Empty commands: $VISUAL/$EDITOR in "
             "a terminal, or xdg-open.");

    ui::section("Tools");
    if (ui::begin_form("tools")) {
        ui::label("Terminal", "e.g. konsole -e   |   kitty   |   xterm -e {cmd}");
        ui::input("##terminal", terminal_, "auto: $TERMINAL or an installed one");
        ui::label("Debug in");
        ui::combo("##frontend", frontend_, {"A terminal window", "Emacs (M-x gdb via emacsclient)"});
        ui::label("Toolchain");
        ui::combo("##toolchain", toolchain_, {"gcc", "clang"});
        ui::label("Projects dir");
        ui::input("##projects_dir", projects_dir_);
        ui::label("Templates", "Extra template directories (also read: ~/.local/share/project-gui/templates)");
        ui::input("##template_dirs", template_dirs_, "dir1:dir2");
        ui::end_form();
    }
    ImGui::EndChild();

    int r = ok_cancel();
    if (r == 1) {
        settings_.editor_preset = editor_presets()[static_cast<std::size_t>(std::max(preset_, 0))].id;
        settings_.editor = trim(editor_);
        settings_.editor_line = trim(editor_line_);
        settings_.editor_terminal = editor_terminal_;
        settings_.terminal = trim(terminal_);
        settings_.debug_frontend = frontend_ == 1 ? "emacs" : "terminal";
        settings_.projects_dir = trim(projects_dir_);
        settings_.default_toolchain = toolchain_ == 1 ? "clang" : "gcc";
        settings_.template_dirs = split(template_dirs_, ':');
        remove_word(settings_.template_dirs, "");
        settings_.save();
    }
    if (r != 0) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    if (r == 1 && done_) done_();
}

} // namespace pgui
