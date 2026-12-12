// page_overview.cpp -- ProjectPage base and the Overview tab.
#include "core/makefile_gen.hpp"
#include "core/strings.hpp"
#include "gui/command_runner.hpp"
#include "gui/pages.hpp"
#include "gui/widgets.hpp"

#include <imgui.h>

#include <algorithm>
#include <functional>
#include <vector>

namespace pgui {

namespace fs = std::filesystem;

// ---- ProjectPage ----------------------------------------------------------

void ProjectPage::mark_dirty() { ctx_.mark_dirty(); }

void ProjectPage::run_make(const std::string& target)
{
    if (!ctx_.has_project() || !ctx_.runner) return;
    std::string cmd = target.empty() ? "make" : "make " + target;
    ctx_.runner->run(cmd, cmd, ctx_.project.root);
}

void ProjectPage::open_in_editor(const fs::path& file)
{
    if (ctx_.has_project() && ctx_.runner)
        ctx_.runner->launch(ctx_.settings.editor_command(file), ctx_.project.root);
}

// ---- OverviewPage ---------------------------------------------------------

namespace {

const std::vector<std::string> kLanguages = {"C", "C++"};
const std::vector<std::string> kToolchains = {"GCC (gcc / g++)", "Clang (clang / clang++)"};
const std::vector<std::string> kKinds = {"Executable", "Static library (.a)", "Shared library (.so)",
                                         "Library (static + shared)"};
const std::vector<std::string> kCStds = {"c89", "c99", "c11", "c17", "c23", "gnu11", "gnu17", "gnu23"};
const std::vector<std::string> kCxxStds = {"c++11", "c++14", "c++17", "c++20", "c++23",
                                           "c++26", "gnu++17", "gnu++20", "gnu++23"};

} // namespace

void OverviewPage::load()
{
    const Project& p = ctx_.project;
    name_ = p.name;
    version_ = p.version;
    description_ = p.description;
    root_ = p.root.string();
    template_ = p.template_id.empty() ? "(blank project)" : p.template_id;
    if (const Template* t = find_template(ctx_.templates, p.template_id)) template_ = t->name + "  [" + t->id + "]";
    language_ = p.language == Language::C ? 0 : 1;
    toolchain_ = p.toolchain == Toolchain::Clang ? 1 : 0;
    kind_ = static_cast<int>(p.kind);
    target_ = p.target;
    c_std_ = p.c_std;
    cxx_std_ = p.cxx_std;
    output_ = "Output: " + p.output_path();
    if (p.kind == TargetKind::Library) output_ += " and " + p.lib_dir + "/lib" + p.target + ".a";
    refresh_makefile_status();
    refresh_tree();
}

void OverviewPage::store()
{
    Project& p = ctx_.project;
    p.name = trim(name_);
    p.version = trim(version_);
    p.description = trim(description_);
    p.language = language_ == 0 ? Language::C : Language::Cxx;
    p.toolchain = toolchain_ == 1 ? Toolchain::Clang : Toolchain::Gcc;
    p.kind = static_cast<TargetKind>(std::max(0, kind_));
    std::string target = trim(target_);
    p.target = target.empty() ? slugify(p.name) : slugify(target);
    p.c_std = trim(c_std_);
    p.cxx_std = trim(cxx_std_);
    if (p.kind != TargetKind::Executable && p.examples_dir.empty()) p.examples_dir = "examples";
}

void OverviewPage::refresh_makefile_status()
{
    MainMakefileStatus st = check_main_makefile(ctx_.project.root);
    if (!st.exists) makefile_status_ = "Makefile: missing (Save creates the default one)";
    else if (st.ok()) makefile_status_ = "Makefile: OK, includes .pgui/config.mk and .pgui/rules.mk";
    else
        makefile_status_ = std::string("Makefile: does NOT include ") +
                           (!st.includes_config ? ".pgui/config.mk " : "") +
                           (!st.includes_rules ? ".pgui/rules.mk" : "") + " (the generated settings are not used)";
    makefile_ok_ = st.ok();
    can_repair_ = st.exists && !st.ok();
}

void OverviewPage::refresh_tree()
{
    tree_.clear();
    if (!ctx_.has_project()) return;
    const Project& p = ctx_.project;
    std::vector<std::string> skip = {".git", p.build_dir, p.bin_dir};
    if (p.kind != TargetKind::Executable) skip.push_back(p.lib_dir);
    int budget = 3000; // do not freeze on huge trees

    std::function<void(const fs::path&, std::vector<Node>&, int)> add = [&](const fs::path& dir,
                                                                            std::vector<Node>& out, int depth) {
        std::error_code ec;
        std::vector<fs::directory_entry> entries;
        for (const auto& e : fs::directory_iterator(dir, ec)) entries.push_back(e);
        std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) {
            if (a.is_directory() != b.is_directory()) return a.is_directory();
            return a.path().filename() < b.path().filename();
        });
        for (const auto& e : entries) {
            if (--budget < 0) return;
            std::string name = e.path().filename().string();
            bool is_dir = e.is_directory(ec);
            if (depth == 0 && is_dir && contains(skip, name)) continue;
            Node n{name + (is_dir ? "/" : ""), e.path(), is_dir, {}};
            if (is_dir && depth < 8) add(e.path(), n.children, depth + 1);
            out.push_back(std::move(n));
        }
    };
    add(p.root, tree_, 0);
    expand_defaults_ = true;
}

void OverviewPage::draw_tree(const std::vector<Node>& nodes, int depth)
{
    const Project& p = ctx_.project;
    for (const Node& n : nodes) {
        ImGui::PushID(n.name.c_str());
        if (n.dir) {
            // the source and include directories start open: that is where people look
            if (depth == 0 && expand_defaults_ && (n.name == p.src_dir + "/" || n.name == p.include_dir + "/"))
                ImGui::SetNextItemOpen(true, ImGuiCond_Always);
            bool open = ImGui::TreeNodeEx(n.name.c_str(), ImGuiTreeNodeFlags_SpanAvailWidth |
                                                              ImGuiTreeNodeFlags_OpenOnArrow |
                                                              ImGuiTreeNodeFlags_OpenOnDoubleClick);
            if (open) {
                draw_tree(n.children, depth + 1);
                ImGui::TreePop();
            }
        } else {
            ImGui::TreeNodeEx(n.name.c_str(), ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen |
                                                  ImGuiTreeNodeFlags_SpanAvailWidth);
            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) open_in_editor(n.path);
            ui::tip("Double-click: open in your editor");
        }
        ImGui::PopID();
    }
}

void OverviewPage::draw()
{
    // files on the left, the settings on the right in one column (one field
    // per line, scrolls vertically only); the bar between them resizes
    const float avail = ImGui::GetContentRegionAvail().x;
    ImGui::BeginChild("files", ImVec2(files_width_, 0), ImGuiChildFlags_None);
    ui::heading("Files");
    ui::tip("Double-click a file to open it in your editor");
    ui::ButtonRow row;
    if (row.button("Refresh")) {
        refresh_tree();
        refresh_makefile_status();
    }
    if (row.button("Folder", "Open the project folder in the file manager") && ctx_.has_project())
        ctx_.runner->launch("xdg-open " + shell_quote(ctx_.project.root.string()), ctx_.project.root);
    if (row.button("Terminal", "A terminal in the project folder") && ctx_.has_project())
        ctx_.runner->launch(ctx_.settings.terminal_command("${SHELL:-sh}"), ctx_.project.root);
    ImGui::BeginChild("tree", ImVec2(0, 0), ImGuiChildFlags_Borders);
    draw_tree(tree_, 0);
    expand_defaults_ = false;
    ImGui::EndChild();
    ImGui::EndChild();

    ImGui::SameLine(0, 0);
    ui::splitter("##files_split", files_width_, 140, std::max(140.0f, avail - 260), true);
    ImGui::SameLine(0, 0);

    ImGui::BeginChild("settings", ImVec2(0, 0), ImGuiChildFlags_None);
    draw_settings();
    ImGui::EndChild();
}

void OverviewPage::draw_settings()
{
    ui::section("Project");
    if (ui::begin_form("identity")) {
        ui::label("Name");
        if (ui::input("##name", name_)) mark_dirty();
        ui::label("Version");
        if (ui::input("##version", version_)) mark_dirty();
        ui::label("Description");
        if (ui::input("##description", description_)) mark_dirty();
        ui::label("Location");
        ui::text_wrapped(root_);
        ui::label("Template");
        ui::text_wrapped(template_);
        ui::end_form();
    }

    ui::section("Target and toolchain");
    if (ui::begin_form("target")) {
        ui::label("Language");
        if (ui::combo("##language", language_, kLanguages)) mark_dirty();
        ui::label("Toolchain");
        if (ui::combo("##toolchain", toolchain_, kToolchains)) mark_dirty();
        ui::label("Builds");
        if (ui::combo("##kind", kind_, kKinds)) mark_dirty();
        ui::label("Target name");
        if (ui::input("##target", target_)) mark_dirty();
        ui::label("C standard");
        if (ui::combo_input("c_std", c_std_, kCStds)) mark_dirty();
        ui::label("C++ standard");
        if (ui::combo_input("cxx_std", cxx_std_, kCxxStds)) mark_dirty();
        ui::end_form();
    }
    ui::hint(output_);

    ui::section("Makefiles");
    ui::text_wrapped(makefile_status_, makefile_ok_ ? &ui::kOk : &ui::kError);
    ui::hint("Makefile is yours (never rewritten). It includes .pgui/config.mk (settings) and "
             ".pgui/rules.mk (rules), which project-gui regenerates on Save. Put overrides between "
             "the two includes.");
    ui::ButtonRow row;
    if (row.button("Edit Makefile")) open_in_editor(ctx_.project.root / "Makefile");
    if (row.button("Edit project.pgui")) open_in_editor(ctx_.project.root / "project.pgui");
    if (row.button("View config.mk")) open_in_editor(ctx_.project.root / ".pgui/config.mk");
    if (row.button("Add missing includes", nullptr, can_repair_)) {
        if (repair_main_makefile(ctx_.project.root)) ctx_.log("added the missing include lines to Makefile");
        refresh_makefile_status();
    }
}

} // namespace pgui
