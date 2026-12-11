// page_overview.cpp -- ProjectPage base and the Overview tab.
#include "core/makefile_gen.hpp"
#include "core/strings.hpp"
#include "gui/command_runner.hpp"
#include "gui/pages.hpp"
#include "gui/widgets.hpp"

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/combobox.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <wx/splitter.h>
#include <wx/wrapsizer.h>
#include <wx/statbox.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/treectrl.h>

#include <algorithm>
#include <functional>
#include <vector>

namespace pgui {

namespace fs = std::filesystem;

// ---- ProjectPage ----------------------------------------------------------

ProjectPage::ProjectPage(wxWindow* parent, ProjectContext& ctx) : wxPanel(parent), ctx_(ctx) {}

void ProjectPage::mark_dirty()
{
    if (!loading_) ctx_.mark_dirty();
}

void ProjectPage::run_make(const std::string& target)
{
    if (!ctx_.has_project() || !ctx_.runner) return;
    std::string cmd = target.empty() ? "make" : "make " + target;
    ctx_.runner->run(cmd, cmd, ctx_.project.root);
}

// ---- helpers shared by the pages -------------------------------------------

namespace {

// a file-tree node remembers its path
struct PathData : wxTreeItemData {
    explicit PathData(fs::path p) : path(std::move(p)) {}
    fs::path path;
};

} // namespace

// ---- OverviewPage ---------------------------------------------------------

OverviewPage::OverviewPage(wxWindow* parent, ProjectContext& ctx) : ProjectPage(parent, ctx)
{
    // files on the left, the settings on the right in one column (one field
    // per line, scrolls vertically only); the splitter lets either side grow
    auto* split = new wxSplitterWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                       wxSP_LIVE_UPDATE | wxSP_3D);
    split->SetMinimumPaneSize(140);
    split->SetSashGravity(0.0);

    // files
    auto* files = new wxPanel(split);
    auto* fsizer = new wxBoxSizer(wxVERTICAL);
    auto* fhead = new wxStaticText(files, wxID_ANY, "Files");
    fhead->SetFont(fhead->GetFont().Bold());
    fhead->SetToolTip("Double-click a file to open it in your editor");
    tree_ = new wxTreeCtrl(files, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                           wxTR_DEFAULT_STYLE | wxTR_HIDE_ROOT);
    tree_->SetToolTip("Double-click: open in your editor");
    auto* fbuttons = button_row();
    auto* refresh = new wxButton(files, wxID_REFRESH, "Refresh", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    auto* open_dir = new wxButton(files, wxID_ANY, "Folder", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    open_dir->SetToolTip("Open the project folder in the file manager");
    auto* term = new wxButton(files, wxID_ANY, "Terminal", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    term->SetToolTip("A terminal in the project folder");
    for (wxButton* b : {refresh, open_dir, term}) fbuttons->Add(b, 0, wxRIGHT | wxBOTTOM, 3);
    fsizer->Add(fhead, 0, wxLEFT | wxTOP, 6);
    fsizer->Add(tree_, 1, wxEXPAND | wxALL, 4);
    fsizer->Add(fbuttons, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);
    files->SetSizer(fsizer);

    auto* scroll = vscrolled(split);
    auto* col = new wxBoxSizer(wxVERTICAL);

    // project identity
    auto* idbox = section(scroll, "Project");
    wxWindow* ib = idbox->GetStaticBox();
    auto* idgrid = form_grid();
    name_ = new wxTextCtrl(ib, wxID_ANY);
    version_ = new wxTextCtrl(ib, wxID_ANY);
    description_ = new wxTextCtrl(ib, wxID_ANY);
    root_ = new WrapText(ib, "");
    template_ = new WrapText(ib, "");
    add_field(idgrid, ib, "Name", name_);
    add_field(idgrid, ib, "Version", version_);
    add_field(idgrid, ib, "Description", description_);
    add_field(idgrid, ib, "Location", root_);
    add_field(idgrid, ib, "Template", template_);
    idbox->Add(idgrid, 0, wxEXPAND | wxALL, 4);
    col->Add(idbox, 0, wxEXPAND | wxALL, 4);

    // what gets built and with what
    auto* tbox = section(scroll, "Target and toolchain");
    wxWindow* tb = tbox->GetStaticBox();
    auto* tgrid = form_grid();
    language_ = new wxChoice(tb, wxID_ANY);
    language_->Append(std::vector<wxString>{"C", "C++"});
    toolchain_ = new wxChoice(tb, wxID_ANY);
    toolchain_->Append(std::vector<wxString>{"GCC (gcc / g++)", "Clang (clang / clang++)"});
    kind_ = new wxChoice(tb, wxID_ANY);
    kind_->Append(std::vector<wxString>{"Executable", "Static library (.a)", "Shared library (.so)",
                   "Library (static + shared)"});
    target_ = new wxTextCtrl(tb, wxID_ANY);
    c_std_ = new wxComboBox(tb, wxID_ANY);
    c_std_->Append(std::vector<wxString>{"c89", "c99", "c11", "c17", "c23", "gnu11", "gnu17", "gnu23"});
    cxx_std_ = new wxComboBox(tb, wxID_ANY);
    cxx_std_->Append(std::vector<wxString>{"c++11", "c++14", "c++17", "c++20", "c++23", "c++26",
                                           "gnu++17", "gnu++20", "gnu++23"});
    output_ = new WrapText(tb, "", true);
    add_field(tgrid, tb, "Language", language_);
    add_field(tgrid, tb, "Toolchain", toolchain_);
    add_field(tgrid, tb, "Builds", kind_);
    add_field(tgrid, tb, "Target name", target_);
    add_field(tgrid, tb, "C standard", c_std_);
    add_field(tgrid, tb, "C++ standard", cxx_std_);
    tbox->Add(tgrid, 0, wxEXPAND | wxALL, 4);
    tbox->Add(output_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
    col->Add(tbox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);

    // the main Makefile and the generated files
    auto* mbox = section(scroll, "Makefiles");
    wxWindow* mb = mbox->GetStaticBox();
    makefile_status_ = new WrapText(mb, "");
    auto* note = new WrapText(mb, "Makefile is yours (never rewritten). It includes .pgui/config.mk "
                                  "(settings) and .pgui/rules.mk (rules), which project-gui regenerates "
                                  "on Save. Put overrides between the two includes.", true);
    auto* mbuttons = button_row();
    auto* edit_mk = new wxButton(mb, wxID_ANY, "Edit Makefile");
    auto* edit_manifest = new wxButton(mb, wxID_ANY, "Edit project.pgui");
    auto* view_config = new wxButton(mb, wxID_ANY, "View config.mk");
    repair_ = new wxButton(mb, wxID_ANY, "Add missing includes");
    for (wxButton* b : {edit_mk, edit_manifest, view_config, repair_}) mbuttons->Add(b, 0, wxRIGHT | wxBOTTOM, 4);
    mbox->Add(makefile_status_, 0, wxEXPAND | wxALL, 4);
    mbox->Add(note, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
    mbox->Add(mbuttons, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);
    col->Add(mbox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
    scroll->SetSizer(col);

    split->SplitVertically(files, scroll, 240);
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(split, 1, wxEXPAND);
    SetSizer(sizer);

    // edits
    for (wxTextCtrl* t : {name_, version_, description_, target_})
        t->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { mark_dirty(); });
    for (wxChoice* c : {language_, toolchain_, kind_})
        c->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { mark_dirty(); });
    for (wxComboBox* c : {c_std_, cxx_std_}) {
        c->Bind(wxEVT_COMBOBOX, [this](wxCommandEvent&) { mark_dirty(); });
        c->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { mark_dirty(); });
    }

    auto open_in_editor = [this](const char* rel) {
        if (ctx_.has_project())
            ctx_.runner->launch(ctx_.settings.editor_command(ctx_.project.root / rel),
                                ctx_.project.root);
    };
    edit_mk->Bind(wxEVT_BUTTON, [=](wxCommandEvent&) { open_in_editor("Makefile"); });
    edit_manifest->Bind(wxEVT_BUTTON, [=](wxCommandEvent&) { open_in_editor("project.pgui"); });
    view_config->Bind(wxEVT_BUTTON, [=](wxCommandEvent&) { open_in_editor(".pgui/config.mk"); });
    repair_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        if (repair_main_makefile(ctx_.project.root))
            ctx_.log("added the missing include lines to Makefile");
        refresh_makefile_status();
    });
    refresh->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        refresh_tree();
        refresh_makefile_status();
    });
    open_dir->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        if (ctx_.has_project())
            ctx_.runner->launch("xdg-open " + shell_quote(ctx_.project.root.string()),
                                ctx_.project.root);
    });
    term->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        if (ctx_.has_project())
            ctx_.runner->launch(ctx_.settings.terminal_command("${SHELL:-sh}"), ctx_.project.root);
    });
    tree_->Bind(wxEVT_TREE_ITEM_ACTIVATED, &OverviewPage::on_tree_activate, this);
}

void OverviewPage::load()
{
    loading_ = true;
    const Project& p = ctx_.project;
    name_->ChangeValue(wxString::FromUTF8(p.name));
    version_->ChangeValue(wxString::FromUTF8(p.version));
    description_->ChangeValue(wxString::FromUTF8(p.description));
    root_->set_text(wxString::FromUTF8(p.root.string()));
    std::string tmpl = p.template_id.empty() ? "(blank project)" : p.template_id;
    if (const Template* t = find_template(ctx_.templates, p.template_id))
        tmpl = t->name + "  [" + t->id + "]";
    template_->set_text(wxString::FromUTF8(tmpl));
    language_->SetSelection(p.language == Language::C ? 0 : 1);
    toolchain_->SetSelection(p.toolchain == Toolchain::Clang ? 1 : 0);
    kind_->SetSelection(static_cast<int>(p.kind));
    target_->ChangeValue(wxString::FromUTF8(p.target));
    c_std_->ChangeValue(wxString::FromUTF8(p.c_std));
    cxx_std_->ChangeValue(wxString::FromUTF8(p.cxx_std));
    std::string out = "Output: " + p.output_path();
    if (p.kind == TargetKind::Library) out += " and " + p.lib_dir + "/lib" + p.target + ".a";
    output_->set_text(wxString::FromUTF8(out));
    refresh_makefile_status();
    refresh_tree();
    loading_ = false;
}

void OverviewPage::store()
{
    Project& p = ctx_.project;
    p.name = trim(name_->GetValue().utf8_string());
    p.version = trim(version_->GetValue().utf8_string());
    p.description = trim(description_->GetValue().utf8_string());
    p.language = language_->GetSelection() == 0 ? Language::C : Language::Cxx;
    p.toolchain = toolchain_->GetSelection() == 1 ? Toolchain::Clang : Toolchain::Gcc;
    p.kind = static_cast<TargetKind>(std::max(0, kind_->GetSelection()));
    std::string target = trim(target_->GetValue().utf8_string());
    p.target = target.empty() ? slugify(p.name) : slugify(target);
    p.c_std = trim(c_std_->GetValue().utf8_string());
    p.cxx_std = trim(cxx_std_->GetValue().utf8_string());
    if (p.kind != TargetKind::Executable && p.examples_dir.empty()) p.examples_dir = "examples";
}

void OverviewPage::refresh_makefile_status()
{
    MainMakefileStatus st = check_main_makefile(ctx_.project.root);
    wxString text;
    if (!st.exists) text = "Makefile: missing (Save creates the default one)";
    else if (st.ok()) text = wxString::FromUTF8("Makefile: OK, includes .pgui/config.mk and .pgui/rules.mk");
    else
        text = wxString("Makefile: does NOT include ") +
               (!st.includes_config ? ".pgui/config.mk " : "") +
               (!st.includes_rules ? ".pgui/rules.mk" : "") +
               " (the generated settings are not used)";
    makefile_status_->set_text(text);
    makefile_status_->set_colour(st.ok() ? wxColour(30, 130, 60) : wxColour(190, 60, 30));
    repair_->Enable(st.exists && !st.ok());
}

void OverviewPage::refresh_tree()
{
    tree_->DeleteAllItems();
    if (!ctx_.has_project()) return;
    const Project& p = ctx_.project;
    wxTreeItemId root = tree_->AddRoot("root");
    std::vector<std::string> skip = {".git", p.build_dir, p.bin_dir};
    if (p.kind != TargetKind::Executable) skip.push_back(p.lib_dir);
    int budget = 3000; // do not freeze on huge trees

    std::function<void(const fs::path&, wxTreeItemId, int)> add = [&](const fs::path& dir,
                                                                      wxTreeItemId parent, int depth) {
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
            wxTreeItemId item = tree_->AppendItem(parent, wxString::FromUTF8(name + (is_dir ? "/" : "")),
                                                  -1, -1, new PathData(e.path()));
            if (is_dir && depth < 8) add(e.path(), item, depth + 1);
        }
    };
    add(p.root, root, 0);
    // expand the source and include directories, which is where people look
    wxTreeItemIdValue cookie;
    for (wxTreeItemId it = tree_->GetFirstChild(root, cookie); it.IsOk();
         it = tree_->GetNextChild(root, cookie)) {
        wxString t = tree_->GetItemText(it);
        if (t == wxString::FromUTF8(p.src_dir + "/") || t == wxString::FromUTF8(p.include_dir + "/"))
            tree_->Expand(it);
    }
}

void OverviewPage::on_tree_activate(wxTreeEvent& event)
{
    auto* data = dynamic_cast<PathData*>(tree_->GetItemData(event.GetItem()));
    if (!data) return;
    std::error_code ec;
    if (fs::is_directory(data->path, ec)) {
        tree_->Toggle(event.GetItem());
        return;
    }
    ctx_.runner->launch(ctx_.settings.editor_command(data->path), ctx_.project.root);
}

} // namespace pgui
