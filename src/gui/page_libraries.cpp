// page_libraries.cpp -- the Libraries tab and the custom-library dialog.
#include "core/strings.hpp"
#include "gui/command_runner.hpp"
#include "gui/pages.hpp"
#include "gui/widgets.hpp"

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/dialog.h>
#include <wx/listctrl.h>
#include <wx/msgdlg.h>
#include <wx/srchctrl.h>
#include <wx/sizer.h>
#include <wx/wrapsizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <map>

namespace pgui {

namespace {

// Dialog that defines a project-local library ([library.X] in project.pgui).
class CustomLibraryDialog : public wxDialog {
public:
    explicit CustomLibraryDialog(wxWindow* parent) : wxDialog(parent, wxID_ANY, "Custom library",
                                                              wxDefaultPosition, wxSize(560, -1),
                                                              wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER)
    {
        auto* grid = new wxFlexGridSizer(2, wxSize(8, 6));
        grid->AddGrowableCol(1);
        auto row = [&](const wxString& text, wxWindow* ctrl, const wxString& tip = "") {
            grid->Add(new wxStaticText(this, wxID_ANY, text), 0, wxALIGN_CENTER_VERTICAL);
            grid->Add(ctrl, 1, wxEXPAND);
            if (!tip.empty()) ctrl->SetToolTip(tip);
        };
        auto text = [&]() { return new wxTextCtrl(this, wxID_ANY); };
        id_ = text();
        name_ = text();
        kind_ = new wxChoice(this, wxID_ANY);
        kind_->Append(std::vector<wxString>{"pkg-config", "flags", "config-tool", "vendored (git)"});
        kind_->SetSelection(0);
        pkg_ = text();
        cflags_ = text();
        libs_ = text();
        cflags_cmd_ = text();
        libs_cmd_ = text();
        git_ = text();
        ref_ = text();
        sources_ = text();
        includes_ = text();
        requires_ = text();
        description_ = text();
        row("Id", id_, "short identifier, e.g. mylib (letters, digits, - and _)");
        row("Name", name_);
        row("Kind", kind_);
        row("pkg-config names", pkg_, "pkg-config: package names, e.g. \"libfoo libbar\"");
        row("Compile flags", cflags_, "flags / vendored: e.g. -I/opt/foo/include -DFOO");
        row("Link flags", libs_, "flags / vendored: e.g. -L/opt/foo/lib -lfoo");
        row("cflags command", cflags_cmd_, "config-tool: command printing compile flags");
        row("libs command", libs_cmd_, "config-tool: command printing link flags");
        row("git URL", git_, "vendored: repository cloned by `make deps`");
        row("git ref", ref_, "vendored: branch or tag (empty = default branch)");
        row("Sources", sources_, "vendored: files to compile, relative to the clone");
        row("Include dirs", includes_, "vendored: relative to the clone (. = its root)");
        row("Requires", requires_, "other library ids added along with this one");
        row("Description", description_);

        auto* sizer = new wxBoxSizer(wxVERTICAL);
        sizer->Add(new wxStaticText(this, wxID_ANY,
                                    "The definition is stored in project.pgui as [library.<id>] "
                                    "and only fills the fields its kind uses."),
                   0, wxALL, 8);
        sizer->Add(grid, 1, wxEXPAND | wxLEFT | wxRIGHT, 8);
        sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, 8);
        SetSizerAndFit(sizer);
        kind_->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { update_enabled(); });
        update_enabled();
    }

    // the library described by the fields
    Library library() const
    {
        auto v = [](wxTextCtrl* t) { return trim(t->GetValue().utf8_string()); };
        Library lib;
        lib.id = slugify(v(id_));
        lib.name = v(name_).empty() ? lib.id : v(name_);
        lib.category = "Custom";
        lib.description = v(description_);
        static const LibraryKind kinds[] = {LibraryKind::PkgConfig, LibraryKind::Flags,
                                            LibraryKind::ConfigTool, LibraryKind::Vendored};
        lib.kind = kinds[std::max(0, kind_->GetSelection())];
        lib.pkgs = split_words(v(pkg_));
        lib.cflags = v(cflags_);
        lib.libs = v(libs_);
        lib.cflags_cmd = v(cflags_cmd_);
        lib.libs_cmd = v(libs_cmd_);
        lib.git = v(git_);
        lib.ref = v(ref_);
        if (lib.kind == LibraryKind::Vendored) lib.dir = "third_party/" + lib.id;
        lib.sources = split_words(v(sources_));
        lib.includes = split_words(v(includes_));
        lib.requires_libs = split_words(v(requires_));
        return lib;
    }

private:
    void update_enabled()
    {
        int k = kind_->GetSelection();
        pkg_->Enable(k == 0);
        cflags_->Enable(k == 1 || k == 3);
        libs_->Enable(k == 1 || k == 3);
        cflags_cmd_->Enable(k == 2);
        libs_cmd_->Enable(k == 2);
        for (wxTextCtrl* t : {git_, ref_, sources_, includes_}) t->Enable(k == 3);
    }

    wxTextCtrl *id_, *name_, *pkg_, *cflags_, *libs_, *cflags_cmd_, *libs_cmd_, *git_, *ref_,
        *sources_, *includes_, *requires_, *description_;
    wxChoice* kind_;
};

} // namespace

LibrariesPage::LibrariesPage(wxWindow* parent, ProjectContext& ctx) : ProjectPage(parent, ctx)
{
    // filters on one line (the search field stretches), buttons on a row
    // that wraps in narrow windows
    auto* bar = new wxBoxSizer(wxHORIZONTAL);
    search_ = new wxSearchCtrl(this, wxID_ANY, "", wxDefaultPosition, wxSize(80, -1));
    search_->SetDescriptiveText("Search libraries");
    category_ = new wxChoice(this, wxID_ANY);
    used_only_ = new wxCheckBox(this, wxID_ANY, "Used only");
    auto* custom = new wxButton(this, wxID_ANY, "Custom library...");
    remove_custom_ = new wxButton(this, wxID_ANY, "Delete custom");
    fetch_ = new wxButton(this, wxID_ANY, "Fetch vendored (make deps)");
    auto* recheck = new wxButton(this, wxID_ANY, "Check again");
    bar->Add(search_, 1, wxRIGHT, 6);
    bar->Add(category_, 0, wxRIGHT, 6);
    bar->Add(used_only_, 0, wxALIGN_CENTER_VERTICAL);
    auto* buttons = button_row();
    for (wxButton* b : {custom, remove_custom_, fetch_, recheck}) buttons->Add(b, 0, wxRIGHT | wxBOTTOM, 4);

    list_ = new wxListCtrl(this, wxID_ANY, wxDefaultPosition, wxSize(80, 120),
                           wxLC_REPORT | wxLC_SINGLE_SEL);
    list_->EnableCheckBoxes(true);
    list_->AppendColumn("Library", wxLIST_FORMAT_LEFT, 230);
    list_->AppendColumn("Category", wxLIST_FORMAT_LEFT, 150);
    list_->AppendColumn("Kind", wxLIST_FORMAT_LEFT, 90);
    list_->AppendColumn("Status", wxLIST_FORMAT_LEFT, 300);
    details_ = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxSize(80, 60),
                              wxTE_MULTILINE | wxTE_READONLY | wxTE_RICH2);
    details_->SetHint("Select a library to see its details");

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(bar, 0, wxEXPAND | wxALL, 6);
    sizer->Add(buttons, 0, wxEXPAND | wxLEFT | wxRIGHT, 6);
    sizer->Add(new WrapText(this,
                            "Tick a library to add it. Dependencies (e.g. the ImGui backends "
                            "pull in imgui and SDL3) are added automatically. Save applies.",
                            true),
               0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);
    sizer->Add(list_, 3, wxEXPAND | wxLEFT | wxRIGHT, 6);
    sizer->Add(details_, 1, wxEXPAND | wxALL, 6);
    SetSizer(sizer);

    search_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { fill_list(); });
    category_->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { fill_list(); });
    used_only_->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { fill_list(); });
    list_->Bind(wxEVT_LIST_ITEM_CHECKED, [this](wxListEvent& e) { on_checked(e, true); });
    list_->Bind(wxEVT_LIST_ITEM_UNCHECKED, [this](wxListEvent& e) { on_checked(e, false); });
    list_->Bind(wxEVT_LIST_ITEM_SELECTED, [this](wxListEvent& e) { show_details(e.GetIndex()); });
    custom->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { on_custom(); });
    remove_custom_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { on_remove_custom(); });
    recheck->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        ctx_.catalog.clear_cache();
        fill_list();
    });
    fetch_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        if (ctx_.dirty()) ctx_.apply(); // config.mk must list the vendored repos first
        ctx_.runner->run("make deps", "make deps", ctx_.project.root, [this](int) { fill_list(); });
    });
}

void LibrariesPage::load()
{
    loading_ = true;
    wxString cat = category_->GetStringSelection();
    category_->Clear();
    category_->Append("All categories");
    for (const auto& c : ctx_.effective_catalog().categories()) category_->Append(wxString::FromUTF8(c));
    if (!cat.empty() && category_->FindString(cat) != wxNOT_FOUND) category_->SetStringSelection(cat);
    else category_->SetSelection(0);
    fill_list();
    loading_ = false;
}

void LibrariesPage::fill_list()
{
    bool was_loading = loading_;
    loading_ = true; // CheckItem() below fires CHECKED events
    LibraryCatalog cat = ctx_.effective_catalog();
    const Project& p = ctx_.project;
    std::vector<std::string> resolved = cat.resolve(p.libraries);
    // who pulls in each implicit dependency
    std::map<std::string, std::string> required_by;
    for (const auto& id : p.libraries)
        if (const Library* lib = cat.find(id))
            for (const auto& dep : cat.resolve(lib->requires_libs))
                if (!contains(p.libraries, dep) && !required_by.count(dep)) required_by[dep] = id;

    std::string query = trim(search_->GetValue().Lower().utf8_string());
    int csel = category_->GetSelection();
    std::string category = csel > 0 ? category_->GetString(csel).utf8_string() : "";

    list_->Freeze();
    list_->DeleteAllItems();
    row_ids_.clear();
    for (const Library* lib : cat.all()) {
        bool used = contains(resolved, lib->id);
        if (used_only_->GetValue() && !used) continue;
        if (!category.empty() && lib->category != category) continue;
        if (!query.empty()) {
            std::string hay = lib->id + " " + lib->name + " " + lib->description + " " + lib->category;
            for (auto& ch : hay) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (hay.find(query) == std::string::npos) continue;
        }
        Availability a = cat.check(*lib, p.root);
        std::string status = a.status;
        if (required_by.count(lib->id)) status = "required by " + required_by[lib->id] + "; " + status;
        if (p.language == Language::C && !lib->supports_c()) status = "C++ only; " + status;

        long row = list_->InsertItem(list_->GetItemCount(),
                                     wxString::FromUTF8(lib->name + (lib->custom ? "  (custom)" : "")));
        list_->SetItem(row, 1, wxString::FromUTF8(lib->category));
        list_->SetItem(row, 2, to_string(lib->kind));
        list_->SetItem(row, 3, wxString::FromUTF8(status));
        list_->CheckItem(row, contains(p.libraries, lib->id));
        if (!a.ok) list_->SetItemTextColour(row, wxColour(170, 60, 40));
        else if (used) list_->SetItemTextColour(row, wxColour(20, 110, 50));
        row_ids_.push_back(lib->id);
    }
    // ids used by the project but unknown to the catalog
    for (const auto& id : p.libraries) {
        if (cat.find(id)) continue;
        long row = list_->InsertItem(list_->GetItemCount(), wxString::FromUTF8(id));
        list_->SetItem(row, 3, "UNKNOWN id: not in the catalog (untick to remove)");
        list_->CheckItem(row, true);
        list_->SetItemTextColour(row, *wxRED);
        row_ids_.push_back(id);
    }
    list_->Thaw();
    if (list_->GetItemCount() > 0) list_->EnsureVisible(0);
    remove_custom_->Disable();
    details_->Clear();
    loading_ = was_loading;
}

void LibrariesPage::show_details(long row)
{
    if (row < 0 || row >= static_cast<long>(row_ids_.size())) return;
    LibraryCatalog cat = ctx_.effective_catalog();
    const Library* lib = cat.find(row_ids_[row]);
    remove_custom_->Enable(lib && lib->custom);
    details_->Clear();
    if (!lib) {
        details_->AppendText("Unknown library id '" + wxString::FromUTF8(row_ids_[row]) + "'.");
        return;
    }
    std::string t = lib->name + "   [" + lib->id + ", " + to_string(lib->kind) + "]\n";
    if (!lib->description.empty()) t += lib->description + "\n";
    t += "\n";
    switch (lib->kind) {
    case LibraryKind::PkgConfig: t += "pkg-config: " + join(lib->pkgs) + "\n"; break;
    case LibraryKind::Flags: break;
    case LibraryKind::ConfigTool:
        t += "compile flags from: " + lib->cflags_cmd + "\nlink flags from: " + lib->libs_cmd + "\n";
        break;
    case LibraryKind::Vendored:
        t += "vendored in " + lib->dir + (lib->git.empty() ? "" : " from " + lib->git) +
             (lib->ref.empty() ? "" : " (" + lib->ref + ")") + "\n";
        if (!lib->sources.empty()) t += "compiled sources: " + join(lib->sources) + "\n";
        break;
    }
    if (!lib->cflags.empty()) t += "compile flags: " + lib->cflags + "\n";
    if (!lib->libs.empty()) t += "link flags: " + lib->libs + "\n";
    if (!lib->requires_libs.empty()) t += "requires: " + join(lib->requires_libs) + "\n";
    Availability a = cat.check(*lib, ctx_.project.root);
    t += "status: " + a.status + "\n";
    if (!a.ok || lib->kind == LibraryKind::PkgConfig) {
        if (!lib->debian.empty()) t += "Debian: sudo apt install " + lib->debian + "\n";
        if (!lib->gentoo.empty()) t += "Gentoo: sudo emerge --ask " + lib->gentoo + "\n";
    }
    if (!lib->url.empty()) t += lib->url + "\n";
    details_->AppendText(wxString::FromUTF8(t));
    details_->ShowPosition(0);
}

void LibrariesPage::on_checked(wxListEvent& event, bool checked)
{
    if (loading_) return;
    long row = event.GetIndex();
    if (row < 0 || row >= static_cast<long>(row_ids_.size())) return;
    const std::string& id = row_ids_[row];
    bool changed = checked ? add_unique(ctx_.project.libraries, id)
                           : remove_word(ctx_.project.libraries, id);
    if (!changed) return;
    mark_dirty();
    ctx_.log(std::string(checked ? "added" : "removed") + " library " + id + " (Save to apply)");
    // statuses of the dependencies change: refill, keeping the selection
    CallAfter([this, row] {
        fill_list();
        if (row < list_->GetItemCount()) {
            list_->SetItemState(row, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
            list_->EnsureVisible(row);
        }
    });
}

void LibrariesPage::on_custom()
{
    CustomLibraryDialog dlg(this);
    while (dlg.ShowModal() == wxID_OK) {
        Library lib = dlg.library();
        if (lib.id.empty() || lib.id == "project") {
            wxMessageBox("The library needs an id.", "Custom library", wxICON_WARNING, this);
            continue;
        }
        IniSection& sec = ctx_.project.raw.section_or_add("library." + lib.id);
        sec.entries.clear();
        library_to_section(lib, sec);
        add_unique(ctx_.project.libraries, lib.id);
        mark_dirty();
        ctx_.log("defined custom library " + lib.id + " (Save to apply)");
        load();
        break;
    }
}

void LibrariesPage::on_remove_custom()
{
    long row = list_->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    if (row < 0 || row >= static_cast<long>(row_ids_.size())) return;
    std::string id = row_ids_[row];
    if (wxMessageBox("Delete the custom library '" + wxString::FromUTF8(id) + "' from project.pgui?",
                     "Delete custom library", wxYES_NO | wxICON_QUESTION, this) != wxYES)
        return;
    // rebuild the manifest without that section
    Ini copy;
    for (const auto& sec : ctx_.project.raw.sections()) {
        if (sec.name == "library." + id) continue;
        for (const auto& [k, v] : sec.entries) copy.set(sec.name, k, v);
    }
    ctx_.project.raw = copy;
    remove_word(ctx_.project.libraries, id);
    mark_dirty();
    load();
}

} // namespace pgui
