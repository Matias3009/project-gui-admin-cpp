// main_frame.cpp -- the main window: menus, toolbar, tabs, welcome page.
#include "gui/main_frame.hpp"

#include "core/makefile_gen.hpp"
#include "core/paths.hpp"
#include "core/strings.hpp"
#include "gui/command_runner.hpp"
#include "gui/dialogs.hpp"

#include <wx/aboutdlg.h>
#include <wx/artprov.h>
#include <wx/button.h>
#include <wx/dirdlg.h>
#include <wx/listbox.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/notebook.h>
#include <wx/simplebook.h>
#include <wx/sizer.h>
#include <wx/splitter.h>
#include <wx/stattext.h>
#include <wx/toolbar.h>

#ifndef PGUI_VERSION
#define PGUI_VERSION "0.1.0"
#endif

namespace pgui {

namespace fs = std::filesystem;

namespace {

// menu/toolbar ids
enum {
    ID_IMPORT = wxID_HIGHEST + 1,
    ID_BUILD,
    ID_RUN,
    ID_RUN_TERMINAL,
    ID_DEBUG_BUILD,
    ID_PROFILE_BUILD,
    ID_TEST,
    ID_CLEAN,
    ID_REBUILD,
    ID_DEPS,
    ID_COMPDB,
    ID_STOP,
    ID_REGEN,
    ID_EDIT_MAKEFILE,
    ID_EDIT_MANIFEST,
    ID_OPEN_FOLDER,
    ID_TERMINAL,
    ID_SETTINGS,
    ID_TOGGLE_LOG,
    ID_RECENT_FIRST, // + index, up to 10
    ID_MODULE_FIRST = ID_RECENT_FIRST + 20,
};

} // namespace

// ---- PguiApp --------------------------------------------------------------

bool PguiApp::OnInit()
{
    SetAppName("project-gui");
    fs::path dir;
    if (argc > 1) {
        dir = fs::absolute(argv[1].utf8_string());
        // a project.pgui (from a file manager or the menu entry): its directory
        std::error_code ec;
        if (fs::is_regular_file(dir, ec)) dir = dir.parent_path();
    }
    auto* frame = new MainFrame(dir);
    frame->Show();
    return true;
}

// ---- MainFrame ------------------------------------------------------------

MainFrame::MainFrame(const fs::path& open_dir)
    : wxFrame(nullptr, wxID_ANY, "project-gui", wxDefaultPosition, wxSize(1060, 720))
{
    ctx_.settings = Settings::load();
    ctx_.catalog = LibraryCatalog::load(data_dir() / "libraries.ini");
    ctx_.reload_templates();
    modules_ = create_modules();

    SetMinSize(wxSize(620, 420));
    auto* split = new wxSplitterWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                       wxSP_LIVE_UPDATE | wxSP_3D);
    split_ = split;
    book_ = new wxSimplebook(split);
    log_ = new LogPanel(split);
    runner_ = std::make_unique<CommandRunner>(log_);
    ctx_.runner = runner_.get();

    book_->AddPage(build_welcome(book_), "welcome");
    tabs_ = new wxNotebook(book_, wxID_ANY);
    pages_.push_back(new OverviewPage(tabs_, ctx_));
    pages_.push_back(new LibrariesPage(tabs_, ctx_));
    pages_.push_back(new BuildPage(tabs_, ctx_));
    pages_.push_back(new LayoutPage(tabs_, ctx_));
    pages_.push_back(new GitPage(tabs_, ctx_));
    for (const auto& m : modules_) {
        auto* page = new ModulePage(tabs_, ctx_, *m);
        module_pages_.push_back(page);
        pages_.push_back(page);
    }
    for (ProjectPage* p : pages_) tabs_->AddPage(p, p->title());
    book_->AddPage(tabs_, "project");

    split->SplitHorizontally(book_, log_, -log_height_);
    split->SetSashGravity(1.0);
    split->SetMinimumPaneSize(34);
    log_->on_hide = [this] { show_log(false); };
    log_->on_status = [this](const wxString& s) { SetStatusText(s); };

    build_menus();
    build_toolbar();
    CreateStatusBar();
    SetStatusText(wxString::FromUTF8("data: " + data_dir().string()));

    ctx_.on_changed = [this] { on_context_changed(); };
    Bind(wxEVT_CLOSE_WINDOW, &MainFrame::on_close, this);

    log_->append(wxString::FromUTF8("project-gui " PGUI_VERSION " - " +
                                    std::to_string(ctx_.catalog.all().size()) + " libraries, " +
                                    std::to_string(ctx_.templates.size()) + " templates\n"));
    on_context_changed();
    if (!open_dir.empty()) CallAfter([this, open_dir] { open_path(open_dir); });
}

MainFrame::~MainFrame()
{
    ctx_.on_changed = nullptr;
    ctx_.runner = nullptr;
}

void MainFrame::build_menus()
{
    auto* file = new wxMenu;
    file->Append(wxID_NEW, "&New project...\tCtrl+N");
    file->Append(wxID_OPEN, "&Open project...\tCtrl+O");
    file->Append(ID_IMPORT, "&Import existing directory...");
    recent_menu_ = new wxMenu;
    file->AppendSubMenu(recent_menu_, "Recent projects");
    file->AppendSeparator();
    file->Append(wxID_SAVE, "&Save settings and regenerate\tCtrl+S");
    file->Append(wxID_CLOSE, "&Close project\tCtrl+W");
    file->AppendSeparator();
    file->Append(ID_SETTINGS, "Se&ttings...");
    file->AppendSeparator();
    file->Append(wxID_EXIT, "&Quit\tCtrl+Q");

    auto* build = new wxMenu;
    build->Append(ID_BUILD, "&Build\tCtrl+B");
    build->Append(ID_RUN, "&Run\tCtrl+R");
    build->Append(ID_RUN_TERMINAL, "Run in &terminal\tCtrl+Shift+R");
    build->Append(ID_TEST, "&Test\tCtrl+T");
    build->AppendSeparator();
    build->Append(ID_DEBUG_BUILD, "&Debug build (ASan/UBSan)");
    build->Append(ID_PROFILE_BUILD, "&Profile build (frame pointers)");
    build->Append(ID_REBUILD, "Re&build all");
    build->Append(ID_CLEAN, "&Clean");
    build->AppendSeparator();
    build->Append(ID_DEPS, "Fetch vendored libraries (make deps)");
    build->Append(ID_COMPDB, "compile_commands.json (make compdb)");
    build->AppendSeparator();
    build->Append(ID_STOP, "&Stop\tCtrl+.");

    auto* project = new wxMenu;
    project->Append(ID_REGEN, "&Regenerate .pgui/*.mk");
    project->Append(ID_EDIT_MAKEFILE, "Edit &Makefile");
    project->Append(ID_EDIT_MANIFEST, "Edit project.&pgui");
    project->AppendSeparator();
    project->Append(ID_OPEN_FOLDER, "Open &folder");
    project->Append(ID_TERMINAL, "Open t&erminal here");

    auto* tools = new wxMenu;
    for (std::size_t i = 0; i < modules_.size(); ++i)
        tools->Append(ID_MODULE_FIRST + static_cast<int>(i),
                      wxString::FromUTF8(modules_[i]->name() +
                                         (modules_[i]->implemented() ? "" : " (planned)")));
    tools->AppendSeparator();
    tools->AppendCheckItem(ID_TOGGLE_LOG, "Show the &output panel\tCtrl+J");

    auto* help = new wxMenu;
    help->Append(wxID_ABOUT, "&About");

    auto* bar = new wxMenuBar;
    bar->Append(file, "&File");
    bar->Append(build, "&Build");
    bar->Append(project, "&Project");
    bar->Append(tools, "&Tools");
    bar->Append(help, "&Help");
    SetMenuBar(bar);

    Bind(wxEVT_MENU, [this](wxCommandEvent&) { new_project(); }, wxID_NEW);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { open_project(); }, wxID_OPEN);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { import_directory(); }, ID_IMPORT);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { save(); }, wxID_SAVE);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { close_project(); }, wxID_CLOSE);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { Close(); }, wxID_EXIT);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) {
        SettingsDialog dlg(this, ctx_.settings);
        if (dlg.ShowModal() == wxID_OK) ctx_.reload_templates();
    }, ID_SETTINGS);

    Bind(wxEVT_MENU, [this](wxCommandEvent&) { make(""); }, ID_BUILD);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { make("run"); }, ID_RUN);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { run_in_terminal(); }, ID_RUN_TERMINAL);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { make("test"); }, ID_TEST);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { make("debug"); }, ID_DEBUG_BUILD);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { make("profile"); }, ID_PROFILE_BUILD);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { make("-B all"); }, ID_REBUILD);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { make("clean"); }, ID_CLEAN);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { make("deps"); }, ID_DEPS);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { make("compdb"); }, ID_COMPDB);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { runner_->stop(); }, ID_STOP);

    Bind(wxEVT_MENU, [this](wxCommandEvent&) {
        if (ctx_.has_project()) save();
    }, ID_REGEN);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) {
        if (ctx_.has_project()) open_in_editor(ctx_.project.root / "Makefile");
    }, ID_EDIT_MAKEFILE);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) {
        if (ctx_.has_project()) open_in_editor(ctx_.project.root / kManifestName);
    }, ID_EDIT_MANIFEST);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) {
        if (ctx_.has_project())
            runner_->launch("xdg-open " + shell_quote(ctx_.project.root.string()), ctx_.project.root);
    }, ID_OPEN_FOLDER);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) {
        if (ctx_.has_project())
            runner_->launch(ctx_.settings.terminal_command("${SHELL:-sh}"), ctx_.project.root);
    }, ID_TERMINAL);

    for (std::size_t i = 0; i < modules_.size(); ++i) {
        std::string id = modules_[i]->id();
        Bind(wxEVT_MENU, [this, id](wxCommandEvent&) {
            if (!ctx_.has_project()) return;
            for (ModulePage* mp : module_pages_)
                if (mp->module().id() == id) tabs_->SetSelection(static_cast<size_t>(tabs_->FindPage(mp)));
        }, ID_MODULE_FIRST + static_cast<int>(i));
    }
    Bind(wxEVT_MENU, [this](wxCommandEvent& e) { show_log(e.IsChecked()); }, ID_TOGGLE_LOG);
    for (int i = 0; i < 10; ++i) {
        Bind(wxEVT_MENU, [this, i](wxCommandEvent&) {
            if (i < static_cast<int>(ctx_.settings.recent_projects.size()))
                open_path(ctx_.settings.recent_projects[static_cast<std::size_t>(i)]);
        }, ID_RECENT_FIRST + i);
    }

    Bind(wxEVT_MENU, [this](wxCommandEvent&) {
        wxAboutDialogInfo info;
        info.SetName("project-gui");
        info.SetVersion(PGUI_VERSION);
        info.SetDescription(
            "Manages C/C++ projects: templates, libraries, Makefiles, flags, directories and git.\n"
            "It is not an IDE: edit code in your editor, build here or with make.\n\n"
            "Makefile = yours, .pgui/config.mk + .pgui/rules.mk = generated from project.pgui.");
        wxAboutBox(info, this);
    }, wxID_ABOUT);
}

void MainFrame::build_toolbar()
{
    // 16 px icons; labels only on the build commands, the others show their
    // name as a tooltip: the whole bar fits a window ~620 px wide
    wxToolBar* tb = CreateToolBar(wxTB_HORIZONTAL | wxTB_HORZ_TEXT | wxTB_FLAT);
    tb->SetToolBitmapSize(wxSize(16, 16));
    auto art = [](const wxArtID& id) {
        return wxArtProvider::GetBitmapBundle(id, wxART_TOOLBAR, wxSize(16, 16));
    };
    tb->AddTool(wxID_NEW, "", art(wxART_NEW), "New project (Ctrl+N)");
    tb->AddTool(wxID_OPEN, "", art(wxART_FILE_OPEN), "Open project (Ctrl+O)");
    tb->AddTool(wxID_SAVE, "", art(wxART_FILE_SAVE), "Save settings and regenerate the build files (Ctrl+S)");
    tb->AddSeparator();
    tb->AddTool(ID_BUILD, "Build", art(wxART_EXECUTABLE_FILE), "make (Ctrl+B)");
    tb->AddTool(ID_RUN, "Run", art(wxART_GO_FORWARD), "make run (Ctrl+R)");
    tb->AddTool(ID_RUN_TERMINAL, "Terminal", art(wxART_GOTO_LAST),
                "make run in a terminal window, for interactive programs (Ctrl+Shift+R)");
    tb->AddTool(ID_TEST, "Test", art(wxART_TICK_MARK), "make test (Ctrl+T)");
    tb->AddTool(ID_DEBUG_BUILD, "Debug build", art(wxART_FIND),
                "make debug: -O0 + sanitizers (the Debugger tab starts gdb)");
    tb->AddTool(ID_CLEAN, "Clean", art(wxART_DELETE), "make clean");
    tb->AddSeparator();
    tb->AddTool(ID_STOP, "", art(wxART_CROSS_MARK), "Stop the running command (Ctrl+.)");
    tb->AddCheckTool(ID_TOGGLE_LOG, "", art(wxART_LIST_VIEW), wxNullBitmap,
                     "Show or hide the output panel (Ctrl+J)");
    tb->ToggleTool(ID_TOGGLE_LOG, true);
    tb->Realize();
}

wxWindow* MainFrame::build_welcome(wxWindow* parent)
{
    auto* panel = new wxPanel(parent);
    auto* title = new wxStaticText(panel, wxID_ANY, "project-gui");
    title->SetFont(title->GetFont().Scaled(2.2f).Bold());
    auto* subtitle = new wxStaticText(
        panel, wxID_ANY,
        "Manage C/C++ projects: templates, libraries, Makefiles, flags, directories and git.\n"
        "Not an IDE: write code in your editor; build, run and configure here.");
    auto* new_btn = new wxButton(panel, wxID_ANY, "New project...");
    auto* open_btn = new wxButton(panel, wxID_ANY, "Open project...");
    auto* import_btn = new wxButton(panel, wxID_ANY, "Import existing directory...");
    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    buttons->Add(new_btn, 0, wxRIGHT, 8);
    buttons->Add(open_btn, 0, wxRIGHT, 8);
    buttons->Add(import_btn, 0);
    welcome_recent_ = new wxListBox(panel, wxID_ANY, wxDefaultPosition, wxSize(560, 220));

    auto* col = new wxBoxSizer(wxVERTICAL);
    col->Add(title, 0, wxBOTTOM, 8);
    col->Add(subtitle, 0, wxBOTTOM, 20);
    col->Add(buttons, 0, wxBOTTOM, 24);
    col->Add(new wxStaticText(panel, wxID_ANY, "Recent projects (double-click to open)"), 0, wxBOTTOM, 4);
    col->Add(welcome_recent_, 0, wxEXPAND);
    auto* outer = new wxBoxSizer(wxVERTICAL);
    outer->AddStretchSpacer(1);
    outer->Add(col, 0, wxALIGN_CENTER_HORIZONTAL);
    outer->AddStretchSpacer(2);
    panel->SetSizer(outer);

    new_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { new_project(); });
    open_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { open_project(); });
    import_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { import_directory(); });
    welcome_recent_->Bind(wxEVT_LISTBOX_DCLICK, [this](wxCommandEvent& e) {
        int i = e.GetSelection();
        if (i >= 0 && i < static_cast<int>(ctx_.settings.recent_projects.size()))
            open_path(ctx_.settings.recent_projects[static_cast<std::size_t>(i)]);
    });
    return panel;
}

void MainFrame::on_context_changed()
{
    if (refreshing_) return;
    refreshing_ = true;
    bool open = ctx_.has_project();
    wxString title = "project-gui";
    if (open)
        title = wxString::FromUTF8((ctx_.dirty() ? "* " : "") + ctx_.project.name + " - " +
                                   ctx_.project.root.string() + " - project-gui");
    SetTitle(title);
    book_->SetSelection(open ? 1 : 0);

    for (int id : std::initializer_list<int>{ID_BUILD, ID_RUN, ID_RUN_TERMINAL, ID_TEST, ID_DEBUG_BUILD, ID_PROFILE_BUILD,
                   ID_REBUILD, ID_CLEAN, ID_DEPS, ID_COMPDB, ID_REGEN, ID_EDIT_MAKEFILE,
                   ID_EDIT_MANIFEST, ID_OPEN_FOLDER, ID_TERMINAL, static_cast<int>(wxID_SAVE),
                   static_cast<int>(wxID_CLOSE)}) {
        GetMenuBar()->Enable(id, open);
        if (GetToolBar() && GetToolBar()->FindById(id)) GetToolBar()->EnableTool(id, open);
    }
    if (ctx_.revision() != loaded_revision_) {
        loaded_revision_ = ctx_.revision();
        reload_pages();
        rebuild_recent();
    }
    refreshing_ = false;
}

void MainFrame::reload_pages()
{
    if (ctx_.has_project()) {
        for (ProjectPage* p : pages_) p->load();
    } else {
        for (ModulePage* p : module_pages_) p->load(); // modules show their "no project" state
    }
}

void MainFrame::rebuild_recent()
{
    while (recent_menu_->GetMenuItemCount() > 0)
        recent_menu_->Destroy(recent_menu_->FindItemByPosition(0));
    welcome_recent_->Clear();
    const auto& recent = ctx_.settings.recent_projects;
    for (std::size_t i = 0; i < recent.size() && i < 10; ++i) {
        recent_menu_->Append(ID_RECENT_FIRST + static_cast<int>(i), wxString::FromUTF8(recent[i]));
        welcome_recent_->Append(wxString::FromUTF8(recent[i]));
    }
    if (recent.empty()) recent_menu_->Append(wxID_ANY, "(none)")->Enable(false);
}

void MainFrame::new_project()
{
    if (!maybe_save()) return;
    NewProjectDialog dlg(this, ctx_);
    if (dlg.ShowModal() != wxID_OK) return;
    CreateOptions opts = dlg.options();
    wxBusyCursor busy;
    CreateResult r = create_project(opts, ctx_.catalog);
    for (const auto& l : r.log) ctx_.log(l);
    if (!r.ok) {
        wxMessageBox(wxString::FromUTF8(join(r.log, "\n")), "Could not create the project",
                     wxICON_ERROR, this);
        return;
    }
    ctx_.log("created " + r.dir.string());
    open_path(r.dir);
    // vendored libraries (e.g. ImGui) are fetched right away so the first build works
    LibraryCatalog cat = ctx_.effective_catalog();
    for (const auto& id : cat.resolve(ctx_.project.libraries))
        if (const Library* lib = cat.find(id); lib && lib->kind == LibraryKind::Vendored) {
            runner_->run("make deps", "make deps", ctx_.project.root, [this](int) {
                ++loaded_revision_; // force the pages to show the fetched state
                reload_pages();
            });
            break;
        }
}

void MainFrame::open_project()
{
    if (!maybe_save()) return;
    wxDirDialog dlg(this, "Open a project directory (with project.pgui)",
                    wxString::FromUTF8(ctx_.settings.projects_dir), wxDD_DIR_MUST_EXIST);
    if (dlg.ShowModal() == wxID_OK) open_path(dlg.GetPath().utf8_string());
}

void MainFrame::import_directory()
{
    if (!maybe_save()) return;
    wxDirDialog dlg(this, "Import an existing C/C++ directory", wxString::FromUTF8(ctx_.settings.projects_dir),
                    wxDD_DIR_MUST_EXIST);
    if (dlg.ShowModal() != wxID_OK) return;
    fs::path dir = dlg.GetPath().utf8_string();
    CreateResult r = import_project(dir, ctx_.catalog);
    for (const auto& l : r.log) ctx_.log(l);
    if (r.ok) open_path(r.dir);
}

void MainFrame::open_path(const fs::path& dir)
{
    if (ctx_.has_project() && ctx_.project.root == fs::absolute(dir).lexically_normal()) return;
    if (!maybe_save()) return;
    if (!Project::is_project(dir)) {
        std::error_code ec;
        if (!fs::is_directory(dir, ec)) {
            wxMessageBox(wxString::FromUTF8(dir.string() + " does not exist."), "Open project",
                         wxICON_WARNING, this);
            remove_word(ctx_.settings.recent_projects, dir.string());
            ctx_.settings.save();
            rebuild_recent();
            return;
        }
        int answer = wxMessageBox(
            wxString::FromUTF8(dir.string() +
                               " has no project.pgui.\n\nImport it? project-gui will write project.pgui "
                               "and .pgui/; an existing Makefile is not modified."),
            "Import directory?", wxYES_NO | wxICON_QUESTION, this);
        if (answer != wxYES) return;
        CreateResult r = import_project(dir, ctx_.catalog);
        for (const auto& l : r.log) ctx_.log(l);
        if (!r.ok) return;
    }
    try {
        ctx_.open(dir);
        ctx_.log("opened " + ctx_.project.root.string());
        // keep the generated files in step with project.pgui and with this
        // version's rules. project.pgui itself is only rewritten on Save, so
        // comments added to it by hand survive opening the project.
        GenerateResult g = write_build_files(ctx_.project, ctx_.catalog);
        for (const auto& w : g.warnings) ctx_.log("warning: " + w);
        ctx_.refresh_compile_commands();
    } catch (const std::exception& e) {
        wxMessageBox(wxString::FromUTF8(e.what()), "Open project", wxICON_ERROR, this);
    }
}

void MainFrame::close_project()
{
    if (!maybe_save()) return;
    ctx_.close();
}

bool MainFrame::save()
{
    if (!ctx_.has_project()) return false;
    for (ProjectPage* p : pages_) p->store();
    if (auto errors = ctx_.project.validate(); !errors.empty()) {
        wxMessageBox(wxString::FromUTF8("Not saved:\n\n" + join(errors, "\n")), "Invalid settings",
                     wxICON_ERROR, this);
        return false;
    }
    try {
        auto warnings = ctx_.apply();
        SetStatusText(warnings.empty() ? "Saved and regenerated"
                                       : wxString::Format("Saved, %zu warning(s): see the output",
                                                          warnings.size()));
    } catch (const std::exception& e) {
        wxMessageBox(wxString::FromUTF8(e.what()), "Save", wxICON_ERROR, this);
        return false;
    }
    return true;
}

bool MainFrame::maybe_save()
{
    if (!ctx_.has_project() || !ctx_.dirty()) return true;
    int answer = wxMessageBox("The project settings have unsaved changes. Save them?", "Unsaved changes",
                              wxYES_NO | wxCANCEL | wxICON_QUESTION, this);
    if (answer == wxCANCEL) return false;
    if (answer == wxYES) return save();
    return true;
}

void MainFrame::make(const std::string& target)
{
    if (!ctx_.has_project()) return;
    if (ctx_.dirty() && !save()) return; // build what is shown, not the old settings
    std::string cmd = target.empty() ? "make" : "make " + target;
    runner_->run(cmd, cmd, ctx_.project.root);
}

void MainFrame::run_in_terminal()
{
    if (!ctx_.has_project()) return;
    if (ctx_.dirty() && !save()) return;
    runner_->launch(ctx_.settings.terminal_command("make run"), ctx_.project.root);
}

void MainFrame::open_in_editor(const fs::path& file)
{
    runner_->launch(ctx_.settings.editor_command(file), file.parent_path());
}

void MainFrame::on_close(wxCloseEvent& event)
{
    if (event.CanVeto() && !maybe_save()) {
        event.Veto();
        return;
    }
    runner_->stop();
    ctx_.settings.save();
    Destroy();
}

void MainFrame::show_log(bool show)
{
    if (show && !split_->IsSplit()) {
        log_->Show();
        split_->SplitHorizontally(book_, log_, -log_height_);
    } else if (!show && split_->IsSplit()) {
        log_height_ = std::max(60, split_->GetSize().y - split_->GetSashPosition());
        split_->Unsplit(log_);
    }
    GetMenuBar()->Check(ID_TOGGLE_LOG, show);
    if (GetToolBar()) GetToolBar()->ToggleTool(ID_TOGGLE_LOG, show);
}

} // namespace pgui
