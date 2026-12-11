// dialogs.cpp -- New Project and Settings dialogs.
#include "gui/dialogs.hpp"

#include "core/editor.hpp"
#include "core/process.hpp"
#include "core/strings.hpp"
#include "gui/widgets.hpp"

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/checklst.h>
#include <wx/choice.h>
#include <wx/combobox.h>
#include <wx/filepicker.h>
#include <wx/listbox.h>
#include <wx/msgdlg.h>
#include <wx/radiobut.h>
#include <wx/sizer.h>
#include <wx/statbox.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

namespace pgui {

namespace fs = std::filesystem;

// ---- NewProjectDialog -----------------------------------------------------

NewProjectDialog::NewProjectDialog(wxWindow* parent, ProjectContext& ctx)
    : wxDialog(parent, wxID_ANY, "New project", wxDefaultPosition, wxDefaultSize,
               wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
      ctx_(ctx)
{
    // name and place
    auto* grid = new wxFlexGridSizer(2, wxSize(8, 6));
    grid->AddGrowableCol(1);
    name_ = new wxTextCtrl(this, wxID_ANY, "my-project");
    description_ = new wxTextCtrl(this, wxID_ANY);
    location_ = new wxDirPickerCtrl(this, wxID_ANY, wxString::FromUTF8(ctx.settings.projects_dir),
                                    "Parent directory", wxDefaultPosition, wxDefaultSize,
                                    wxDIRP_USE_TEXTCTRL);
    final_dir_ = new wxStaticText(this, wxID_ANY, "");
    toolchain_ = new wxChoice(this, wxID_ANY);
    toolchain_->Append(std::vector<wxString>{"GCC (gcc / g++)", "Clang (clang / clang++)"});
    toolchain_->SetSelection(ctx.settings.default_toolchain == "clang" ? 1 : 0);
    grid->Add(new wxStaticText(this, wxID_ANY, "Name"), 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(name_, 1, wxEXPAND);
    grid->Add(new wxStaticText(this, wxID_ANY, "Description"), 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(description_, 1, wxEXPAND);
    grid->Add(new wxStaticText(this, wxID_ANY, "Create in"), 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(location_, 1, wxEXPAND);
    grid->AddSpacer(0);
    grid->Add(final_dir_, 1, wxEXPAND);
    grid->Add(new wxStaticText(this, wxID_ANY, "Toolchain"), 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(toolchain_, 1, wxEXPAND);

    // start from
    auto* sbox = new wxStaticBoxSizer(wxVERTICAL, this, "Start from");
    wxWindow* sb = sbox->GetStaticBox();
    blank_ = new wxRadioButton(sb, wxID_ANY, "Blank project", wxDefaultPosition, wxDefaultSize,
                               wxRB_GROUP);
    from_template_ = new wxRadioButton(sb, wxID_ANY, "Template");
    auto* blank_grid = new wxFlexGridSizer(6, wxSize(6, 4));
    language_ = new wxChoice(sb, wxID_ANY);
    language_->Append(std::vector<wxString>{"C", "C++"});
    language_->SetSelection(1);
    kind_ = new wxChoice(sb, wxID_ANY);
    kind_->Append(std::vector<wxString>{"Executable", "Static library", "Shared library", "Library (static + shared)"});
    kind_->SetSelection(0);
    standard_ = new wxComboBox(sb, wxID_ANY);
    blank_grid->Add(new wxStaticText(sb, wxID_ANY, "Language"), 0, wxALIGN_CENTER_VERTICAL);
    blank_grid->Add(language_);
    blank_grid->Add(new wxStaticText(sb, wxID_ANY, "Builds"), 0, wxALIGN_CENTER_VERTICAL);
    blank_grid->Add(kind_);
    blank_grid->Add(new wxStaticText(sb, wxID_ANY, "Standard"), 0, wxALIGN_CENTER_VERTICAL);
    blank_grid->Add(standard_);
    templates_ = new wxListBox(sb, wxID_ANY, wxDefaultPosition, wxSize(-1, 170));
    for (const auto& t : ctx.templates)
        templates_->Append(wxString::FromUTF8(t.name + "   (" + to_string(t.language) + ", " +
                                              t.category + ")"));
    if (!ctx.templates.empty()) templates_->SetSelection(0);
    template_info_ = new wxStaticText(sb, wxID_ANY, "");
    sbox->Add(blank_, 0, wxALL, 4);
    sbox->Add(blank_grid, 0, wxLEFT | wxBOTTOM, 24);
    sbox->Add(from_template_, 0, wxALL, 4);
    sbox->Add(templates_, 1, wxEXPAND | wxLEFT | wxRIGHT, 24);
    sbox->Add(template_info_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 24);

    // libraries
    auto* lbox = new wxStaticBoxSizer(wxVERTICAL, this, "Libraries (more in the Libraries tab later)");
    libraries_ = new wxCheckListBox(lbox->GetStaticBox(), wxID_ANY, wxDefaultPosition, wxSize(260, -1));
    for (const Library* lib : ctx.catalog.all()) {
        Availability a = ctx.catalog.check(*lib, {});
        libraries_->Append(wxString::FromUTF8(lib->name + (a.ok ? "" : "  (missing)")));
        library_ids_.push_back(lib->id);
    }
    lbox->Add(libraries_, 1, wxEXPAND | wxALL, 4);

    // options
    git_ = new wxCheckBox(this, wxID_ANY, "git init + first commit");
    git_->SetValue(true);
    minidoc_ = new wxCheckBox(this, wxID_ANY, "minidoc (tools/minidoc.el, make docs)");
    minidoc_->SetValue(true);
    sample_ = new wxCheckBox(this, wxID_ANY, "hello-world source (blank projects)");
    sample_->SetValue(true);
    auto* opts = new wxBoxSizer(wxHORIZONTAL);
    opts->Add(git_, 0, wxRIGHT, 12);
    opts->Add(minidoc_, 0, wxRIGHT, 12);
    opts->Add(sample_, 0);

    auto* middle = new wxBoxSizer(wxHORIZONTAL);
    middle->Add(sbox, 3, wxEXPAND | wxRIGHT, 8);
    middle->Add(lbox, 2, wxEXPAND);

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(grid, 0, wxEXPAND | wxALL, 10);
    sizer->Add(middle, 1, wxEXPAND | wxLEFT | wxRIGHT, 10);
    sizer->Add(opts, 0, wxALL, 10);
    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, 10);
    SetSizerAndFit(sizer);
    SetSize(wxSize(900, 640));
    CentreOnParent();

    auto refresh = [this](wxCommandEvent&) { update(); };
    name_->Bind(wxEVT_TEXT, refresh);
    location_->Bind(wxEVT_DIRPICKER_CHANGED, [this](wxFileDirPickerEvent&) { update(); });
    blank_->Bind(wxEVT_RADIOBUTTON, refresh);
    from_template_->Bind(wxEVT_RADIOBUTTON, refresh);
    language_->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
        standard_->SetValue(language_->GetSelection() == 0 ? "c17" : "c++20");
        update();
    });
    templates_->Bind(wxEVT_LISTBOX, [this](wxCommandEvent&) {
        from_template_->SetValue(true);
        update();
    });
    Bind(wxEVT_BUTTON, &NewProjectDialog::on_ok, this, wxID_OK);
    standard_->SetValue("c++20");
    name_->SetFocus();
    name_->SelectAll();
    update();
}

void NewProjectDialog::update()
{
    // the standard list follows the language
    bool c = language_->GetSelection() == 0;
    wxString std = standard_->GetValue();
    standard_->Clear();
    if (c) standard_->Append(std::vector<wxString>{"c99", "c11", "c17", "c23", "gnu17"});
    else standard_->Append(std::vector<wxString>{"c++17", "c++20", "c++23", "c++26", "gnu++20"});
    standard_->SetValue(std);

    bool blank = blank_->GetValue();
    language_->Enable(blank);
    kind_->Enable(blank);
    standard_->Enable(blank);
    sample_->Enable(blank);

    std::string dir = (fs::path(location_->GetPath().utf8_string()) /
                       slugify(name_->GetValue().utf8_string()))
                          .string();
    final_dir_->SetLabel(wxString::FromUTF8("-> " + dir));

    int sel = templates_->GetSelection();
    if (!blank && sel != wxNOT_FOUND && sel < static_cast<int>(ctx_.templates.size())) {
        const Template& t = ctx_.templates[static_cast<std::size_t>(sel)];
        std::string info = t.description;
        if (auto libs = t.libraries(); !libs.empty()) info += "\nLibraries: " + join(libs);
        template_info_->SetLabel(wxString::FromUTF8(info));
        template_info_->Wrap(460);
    } else {
        template_info_->SetLabel("");
    }
    Layout();
}

CreateOptions NewProjectDialog::options() const
{
    CreateOptions o;
    o.name = trim(name_->GetValue().utf8_string());
    o.description = trim(description_->GetValue().utf8_string());
    o.dir = fs::path(location_->GetPath().utf8_string()) / slugify(o.name);
    o.toolchain = toolchain_->GetSelection() == 1 ? Toolchain::Clang : Toolchain::Gcc;
    int sel = templates_->GetSelection();
    if (from_template_->GetValue() && sel != wxNOT_FOUND)
        o.tmpl = &ctx_.templates[static_cast<std::size_t>(sel)];
    o.language = language_->GetSelection() == 0 ? Language::C : Language::Cxx;
    o.kind = static_cast<TargetKind>(std::max(0, kind_->GetSelection()));
    std::string std = trim(standard_->GetValue().utf8_string());
    if (o.language == Language::C) o.c_std = std.empty() ? "c17" : std;
    else o.cxx_std = std.empty() ? "c++20" : std;
    for (unsigned i = 0; i < libraries_->GetCount(); ++i)
        if (libraries_->IsChecked(i)) o.libraries.push_back(library_ids_[i]);
    o.git_init = git_->GetValue();
    o.minidoc = minidoc_->GetValue();
    o.sample_code = sample_->GetValue();
    return o;
}

void NewProjectDialog::on_ok(wxCommandEvent& event)
{
    CreateOptions o = options();
    if (o.name.empty()) {
        wxMessageBox("Give the project a name.", "New project", wxICON_WARNING, this);
        return;
    }
    if (from_template_->GetValue() && !o.tmpl) {
        wxMessageBox("Pick a template.", "New project", wxICON_WARNING, this);
        return;
    }
    std::error_code ec;
    if (fs::exists(o.dir, ec) && !fs::is_empty(o.dir, ec)) {
        wxMessageBox(wxString::FromUTF8(o.dir.string() + " already exists and is not empty."),
                     "New project", wxICON_WARNING, this);
        return;
    }
    event.Skip(); // closes the dialog with wxID_OK
}

// ---- SettingsDialog -------------------------------------------------------

SettingsDialog::SettingsDialog(wxWindow* parent, Settings& settings)
    : wxDialog(parent, wxID_ANY, "Settings", wxDefaultPosition, wxDefaultSize,
               wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
      settings_(settings)
{
    auto* scroll = vscrolled(this);
    auto* col = new wxBoxSizer(wxVERTICAL);

    // the code editor: a preset fills the two commands, which stay editable
    auto* ebox = section(scroll, "Code editor");
    wxWindow* eb = ebox->GetStaticBox();
    auto* egrid = form_grid();
    preset_ = new wxChoice(eb, wxID_ANY);
    int sel = 0;
    for (std::size_t i = 0; i < editor_presets().size(); ++i) {
        const auto& p = editor_presets()[i];
        bool installed = p.exe.empty() || find_executable(p.exe).has_value();
        preset_->Append(wxString::FromUTF8(p.name + (installed ? "" : "  (not installed)")));
        if (p.id == settings.editor_preset) sel = static_cast<int>(i);
    }
    preset_->SetSelection(sel);
    editor_ = new wxTextCtrl(eb, wxID_ANY, wxString::FromUTF8(settings.editor));
    editor_->SetHint("{file} = the file");
    editor_line_ = new wxTextCtrl(eb, wxID_ANY, wxString::FromUTF8(settings.editor_line));
    editor_line_->SetHint("{file}, {line}");
    editor_terminal_ = new wxCheckBox(eb, wxID_ANY, "Runs in a terminal window (vim, nano...)");
    editor_terminal_->SetValue(settings.editor_terminal);
    add_field(egrid, eb, "Editor", preset_);
    add_field(egrid, eb, "Open file", editor_);
    add_field(egrid, eb, "Open at line", editor_line_);
    egrid->AddSpacer(0);
    egrid->Add(editor_terminal_, 0);
    ebox->Add(egrid, 0, wxEXPAND | wxALL, 4);
    ebox->Add(new WrapText(eb, "Used for double-clicks in the file tree and the function graph. Empty "
                               "commands: $VISUAL/$EDITOR in a terminal, or xdg-open.", true),
              0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
    col->Add(ebox, 0, wxEXPAND | wxALL, 6);

    auto* tbox = section(scroll, "Tools");
    wxWindow* tb = tbox->GetStaticBox();
    auto* tgrid = form_grid();
    terminal_ = new wxTextCtrl(tb, wxID_ANY, wxString::FromUTF8(settings.terminal));
    terminal_->SetHint("auto: $TERMINAL or an installed one");
    terminal_->SetToolTip("e.g. konsole -e   |   kitty   |   xterm -e {cmd}");
    frontend_ = new wxChoice(tb, wxID_ANY);
    frontend_->Append(std::vector<wxString>{"A terminal window", "Emacs (M-x gdb via emacsclient)"});
    frontend_->SetSelection(settings.debug_frontend == "emacs" ? 1 : 0);
    toolchain_ = new wxChoice(tb, wxID_ANY);
    toolchain_->Append(std::vector<wxString>{"gcc", "clang"});
    toolchain_->SetSelection(settings.default_toolchain == "clang" ? 1 : 0);
    projects_dir_ = new wxTextCtrl(tb, wxID_ANY, wxString::FromUTF8(settings.projects_dir));
    template_dirs_ = new wxTextCtrl(tb, wxID_ANY, wxString::FromUTF8(join(settings.template_dirs, ":")));
    template_dirs_->SetHint("dir1:dir2");
    template_dirs_->SetToolTip("Extra template directories (also read: ~/.local/share/project-gui/templates)");
    add_field(tgrid, tb, "Terminal", terminal_);
    add_field(tgrid, tb, "Debug in", frontend_);
    add_field(tgrid, tb, "Toolchain", toolchain_);
    add_field(tgrid, tb, "Projects dir", projects_dir_);
    add_field(tgrid, tb, "Templates", template_dirs_);
    tbox->Add(tgrid, 0, wxEXPAND | wxALL, 4);
    col->Add(tbox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);
    scroll->SetSizer(col);

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(scroll, 1, wxEXPAND);
    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, 8);
    SetSizer(sizer);
    SetSize(FromDIP(wxSize(600, 500)));
    SetMinSize(FromDIP(wxSize(380, 300)));

    preset_->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
        const auto& p = editor_presets()[static_cast<std::size_t>(preset_->GetSelection())];
        if (p.id == "custom") return;
        editor_->ChangeValue(wxString::FromUTF8(p.open));
        editor_line_->ChangeValue(wxString::FromUTF8(p.open_line));
        editor_terminal_->SetValue(p.terminal);
    });
    // typing a command makes it a custom one
    for (wxTextCtrl* t : {editor_, editor_line_})
        t->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { preset_->SetSelection(static_cast<int>(editor_presets().size()) - 1); });
    Bind(wxEVT_BUTTON, &SettingsDialog::on_ok, this, wxID_OK);
}

void SettingsDialog::on_ok(wxCommandEvent& event)
{
    settings_.editor_preset = editor_presets()[static_cast<std::size_t>(std::max(preset_->GetSelection(), 0))].id;
    settings_.editor = trim(editor_->GetValue().utf8_string());
    settings_.editor_line = trim(editor_line_->GetValue().utf8_string());
    settings_.editor_terminal = editor_terminal_->GetValue();
    settings_.terminal = trim(terminal_->GetValue().utf8_string());
    settings_.debug_frontend = frontend_->GetSelection() == 1 ? "emacs" : "terminal";
    settings_.projects_dir = trim(projects_dir_->GetValue().utf8_string());
    settings_.default_toolchain = toolchain_->GetSelection() == 1 ? "clang" : "gcc";
    settings_.template_dirs = split(template_dirs_->GetValue().utf8_string(), ':');
    remove_word(settings_.template_dirs, "");
    settings_.save();
    event.Skip();
}

} // namespace pgui
