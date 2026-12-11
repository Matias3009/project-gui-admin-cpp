// page_build.cpp -- the Build (flags) and Layout (directories) tabs.
#include "core/makefile_gen.hpp"
#include "core/strings.hpp"
#include "gui/pages.hpp"
#include "gui/widgets.hpp"

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/listbox.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <wx/statbox.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/textdlg.h>
#include <wx/wrapsizer.h>

namespace pgui {

namespace fs = std::filesystem;

namespace {

std::string value_of(wxTextCtrl* t) { return trim(t->GetValue().utf8_string()); }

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

} // namespace

// ---- BuildPage ------------------------------------------------------------

BuildPage::BuildPage(wxWindow* parent, ProjectContext& ctx) : ProjectPage(parent, ctx)
{
    auto* scroll = vscrolled(this);
    auto* form = new wxBoxSizer(wxVERTICAL);

    auto field = [&](wxWindow* box, wxFlexGridSizer* grid, const wxString& text,
                     const wxString& tip) {
        auto* t = new wxTextCtrl(box, wxID_ANY);
        t->SetToolTip(tip);
        t->SetMinSize(wxSize(80, -1));
        grid->Add(new wxStaticText(box, wxID_ANY, text), 0, wxALIGN_CENTER_VERTICAL);
        grid->Add(t, 1, wxEXPAND);
        t->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { mark_dirty(); });
        return t;
    };

    // compile flags
    auto* cbox = new wxStaticBoxSizer(wxVERTICAL, scroll, "Compiling");
    wxWindow* cb = cbox->GetStaticBox();
    auto* cgrid = new wxFlexGridSizer(2, wxSize(8, 6));
    cgrid->AddGrowableCol(1);
    warnings_ = field(cb, cgrid, "Warnings", "WARN: applied to your sources, not to vendored code");
    optimize_ = field(cb, cgrid, "Optimization", "OPT: flags of the normal build (make)");
    defines_ = field(cb, cgrid, "Defines", "DEFINES: NAME or NAME=value, space separated (-D is added)");
    cppflags_ = field(cb, cgrid, "Extra CPPFLAGS", "preprocessor flags, e.g. -I/opt/include");
    cflags_ = field(cb, cgrid, "Extra CFLAGS", "flags for C files only");
    cxxflags_ = field(cb, cgrid, "Extra CXXFLAGS", "flags for C++ files only");
    cbox->Add(cgrid, 0, wxEXPAND | wxALL, 6);
    auto* presets = button_row();
    auto* wpreset = new wxChoice(cb, wxID_ANY);
    wpreset->Append("Warning preset...");
    for (const auto& p : kWarningPresets) wpreset->Append(p.name);
    wpreset->SetSelection(0);
    auto* opreset = new wxChoice(cb, wxID_ANY);
    opreset->Append("Optimization preset...");
    for (const auto& p : kOptPresets) opreset->Append(p.name);
    opreset->SetSelection(0);
    presets->Add(wpreset, 0, wxRIGHT | wxBOTTOM, 6);
    presets->Add(opreset, 0, wxBOTTOM, 6);
    cbox->Add(presets, 0, wxEXPAND | wxLEFT | wxRIGHT, 6);
    form->Add(cbox, 0, wxEXPAND | wxALL, 6);

    // linking
    auto* lbox = new wxStaticBoxSizer(wxVERTICAL, scroll, "Linking and running");
    wxWindow* lb = lbox->GetStaticBox();
    auto* lgrid = new wxFlexGridSizer(2, wxSize(8, 6));
    lgrid->AddGrowableCol(1);
    ldflags_ = field(lb, lgrid, "Extra LDFLAGS", "linker flags, e.g. -L/opt/lib -Wl,--as-needed");
    ldlibs_ = field(lb, lgrid, "Extra LDLIBS", "libraries not in the catalog, e.g. -lfoo");
    run_args_ = field(lb, lgrid, "Run arguments", "RUN_ARGS: passed to the program by `make run`");
    lbox->Add(lgrid, 0, wxEXPAND | wxALL, 6);
    form->Add(lbox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);

    // variants
    auto* vbox = new wxStaticBoxSizer(wxVERTICAL, scroll, "Build variants");
    wxWindow* vb = vbox->GetStaticBox();
    auto* vgrid = new wxFlexGridSizer(2, wxSize(8, 6));
    vgrid->AddGrowableCol(1);
    debug_optimize_ = field(vb, vgrid, "make debug: flags", "DEBUG_OPT, e.g. -O0 -g3");
    sanitizers_ = field(vb, vgrid, "make debug: sanitizers",
                        "comma list for -fsanitize=: address,undefined,leak  (thread excludes address)");
    profile_optimize_ = field(vb, vgrid, "make profile: flags",
                              "PROFILE_OPT: keep -fno-omit-frame-pointer for usable perf call stacks");
    vbox->Add(vgrid, 0, wxEXPAND | wxALL, 6);
    form->Add(vbox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);

    // preview
    auto* pbox = new wxStaticBoxSizer(wxVERTICAL, scroll, "Preview of .pgui/config.mk");
    wxWindow* pb = pbox->GetStaticBox();
    preview_ = new wxTextCtrl(pb, wxID_ANY, "", wxDefaultPosition, wxSize(80, 220),
                              wxTE_MULTILINE | wxTE_READONLY | wxHSCROLL);
    preview_->SetFont(wxFont(wxFontInfo(9).Family(wxFONTFAMILY_TELETYPE)));
    auto* refresh = new wxButton(pb, wxID_REFRESH, "Update preview");
    pbox->Add(preview_, 1, wxEXPAND | wxALL, 4);
    pbox->Add(refresh, 0, wxALL, 4);
    form->Add(pbox, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);

    scroll->SetSizer(form);
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(scroll, 1, wxEXPAND);
    SetSizer(sizer);

    wpreset->Bind(wxEVT_CHOICE, [this, wpreset](wxCommandEvent&) {
        int i = wpreset->GetSelection();
        if (i > 0) warnings_->SetValue(kWarningPresets[i - 1].flags);
        wpreset->SetSelection(0);
    });
    opreset->Bind(wxEVT_CHOICE, [this, opreset](wxCommandEvent&) {
        int i = opreset->GetSelection();
        if (i > 0) optimize_->SetValue(kOptPresets[i - 1].flags);
        opreset->SetSelection(0);
    });
    refresh->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { refresh_preview(); });
}

void BuildPage::load()
{
    loading_ = true;
    const Project& p = ctx_.project;
    auto set = [](wxTextCtrl* t, const std::string& v) { t->ChangeValue(wxString::FromUTF8(v)); };
    set(warnings_, p.warnings);
    set(optimize_, p.optimize);
    set(debug_optimize_, p.debug_optimize);
    set(sanitizers_, p.sanitizers);
    set(profile_optimize_, p.profile_optimize);
    set(defines_, p.defines);
    set(cppflags_, p.cppflags);
    set(cflags_, p.cflags);
    set(cxxflags_, p.cxxflags);
    set(ldflags_, p.ldflags);
    set(ldlibs_, p.ldlibs);
    set(run_args_, p.run_args);
    refresh_preview();
    loading_ = false;
}

void BuildPage::store()
{
    Project& p = ctx_.project;
    p.warnings = value_of(warnings_);
    p.optimize = value_of(optimize_);
    p.debug_optimize = value_of(debug_optimize_);
    p.sanitizers = value_of(sanitizers_);
    p.profile_optimize = value_of(profile_optimize_);
    p.defines = value_of(defines_);
    p.cppflags = value_of(cppflags_);
    p.cflags = value_of(cflags_);
    p.cxxflags = value_of(cxxflags_);
    p.ldflags = value_of(ldflags_);
    p.ldlibs = value_of(ldlibs_);
    p.run_args = value_of(run_args_);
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
    preview_->ChangeValue(wxString::FromUTF8(text));
}

// ---- LayoutPage -----------------------------------------------------------

LayoutPage::LayoutPage(wxWindow* parent, ProjectContext& ctx) : ProjectPage(parent, ctx)
{
    auto* scroll = vscrolled(this);
    auto* dbox = new wxStaticBoxSizer(wxVERTICAL, scroll, "Directories (relative to the project root)");
    wxWindow* db = dbox->GetStaticBox();
    auto* grid = new wxFlexGridSizer(2, wxSize(8, 6));
    grid->AddGrowableCol(1);
    auto field = [&](const wxString& text, const wxString& tip) {
        auto* t = new wxTextCtrl(db, wxID_ANY);
        t->SetToolTip(tip);
        t->SetMinSize(wxSize(80, -1));
        grid->Add(new wxStaticText(db, wxID_ANY, text), 0, wxALIGN_CENTER_VERTICAL);
        grid->Add(t, 1, wxEXPAND);
        t->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { mark_dirty(); });
        return t;
    };
    src_ = field("Sources", "every .c/.cpp/.cc/.cxx below it is compiled (subdirectories too)");
    include_ = field("Public headers", "added with -I");
    build_ = field("Objects", "object and dependency files (removed by make clean)");
    bin_ = field("Programs", "executables (removed by make clean)");
    lib_ = field("Libraries", "lib*.a / lib*.so for library projects");
    examples_ = field("Examples", "library projects: each file becomes a program linked with the library");
    tests_ = field("Tests", "make test: each file becomes a test program (exit 0 = pass)");
    dbox->Add(grid, 0, wxEXPAND | wxALL, 6);

    auto list_box = [&](const wxString& title, wxListBox*& list, const wxString& prompt) {
        auto* box = new wxStaticBoxSizer(wxVERTICAL, scroll, title);
        wxWindow* b = box->GetStaticBox();
        list = new wxListBox(b, wxID_ANY, wxDefaultPosition, wxSize(80, 90));
        auto* add = new wxButton(b, wxID_ADD, "Add...");
        auto* remove = new wxButton(b, wxID_REMOVE, "Remove");
        auto* row = new wxBoxSizer(wxHORIZONTAL);
        row->Add(add, 0, wxRIGHT, 4);
        row->Add(remove, 0);
        box->Add(list, 1, wxEXPAND | wxALL, 4);
        box->Add(row, 0, wxALL, 4);
        wxListBox* l = list;
        add->Bind(wxEVT_BUTTON, [this, l, prompt](wxCommandEvent&) {
            wxString v = wxGetTextFromUser(prompt, "Add directory", "", this);
            v.Trim().Trim(false);
            if (!v.empty() && l->FindString(v) == wxNOT_FOUND) {
                l->Append(v);
                mark_dirty();
            }
        });
        remove->Bind(wxEVT_BUTTON, [this, l](wxCommandEvent&) {
            int i = l->GetSelection();
            if (i != wxNOT_FOUND) {
                l->Delete(static_cast<unsigned>(i));
                mark_dirty();
            }
        });
        return box;
    };

    // one under the other: fits narrow windows
    auto* lists = new wxBoxSizer(wxVERTICAL);
    lists->Add(list_box("Extra directories (created and kept)", extra_,
                        "Directory to create, e.g. docs, assets, scripts, third_party"),
               0, wxEXPAND | wxBOTTOM, 6);
    lists->Add(list_box("Extra include directories (-I)", include_extra_,
                        "Include directory, e.g. src/internal or /opt/foo/include"),
               0, wxEXPAND);

    auto* create = new wxButton(scroll, wxID_ANY, "Create missing directories now");
    auto* form = new wxBoxSizer(wxVERTICAL);
    form->Add(dbox, 0, wxEXPAND | wxALL, 6);
    form->Add(lists, 0, wxEXPAND | wxLEFT | wxRIGHT, 6);
    form->Add(create, 0, wxALL, 6);
    scroll->SetSizer(form);
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(scroll, 1, wxEXPAND);
    SetSizer(sizer);

    create->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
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
    });
}

void LayoutPage::load()
{
    loading_ = true;
    const Project& p = ctx_.project;
    auto set = [](wxTextCtrl* t, const std::string& v) { t->ChangeValue(wxString::FromUTF8(v)); };
    set(src_, p.src_dir);
    set(include_, p.include_dir);
    set(build_, p.build_dir);
    set(bin_, p.bin_dir);
    set(lib_, p.lib_dir);
    set(examples_, p.examples_dir);
    set(tests_, p.tests_dir);
    extra_->Clear();
    for (const auto& d : p.extra_dirs) extra_->Append(wxString::FromUTF8(d));
    include_extra_->Clear();
    for (const auto& d : p.include_dirs) include_extra_->Append(wxString::FromUTF8(d));
    loading_ = false;
}

void LayoutPage::store()
{
    Project& p = ctx_.project;
    auto dir = [](wxTextCtrl* t, const char* def) {
        std::string v = value_of(t);
        while (v.size() > 1 && v.back() == '/') v.pop_back();
        return v.empty() ? std::string(def) : v;
    };
    p.src_dir = dir(src_, "src");
    p.include_dir = value_of(include_);
    p.build_dir = dir(build_, "build");
    p.bin_dir = dir(bin_, "bin");
    p.lib_dir = dir(lib_, "lib");
    p.examples_dir = value_of(examples_);
    p.tests_dir = value_of(tests_);
    p.extra_dirs.clear();
    for (unsigned i = 0; i < extra_->GetCount(); ++i)
        p.extra_dirs.push_back(extra_->GetString(i).utf8_string());
    p.include_dirs.clear();
    for (unsigned i = 0; i < include_extra_->GetCount(); ++i)
        p.include_dirs.push_back(include_extra_->GetString(i).utf8_string());
}

} // namespace pgui
