// main_frame.hpp -- the application object and the main window.
//
//   +-------------------------------------------------------------+
//   | menu: File  Build  Project  Tools  Help                     |
//   | toolbar: New Open Save | Build Run Terminal Test Clean Stop |
//   +-------------------------------------------------------------+
//   | Overview | Libraries | Build | Layout | Git | Tools         |   <- tabs
//   |                                                             |      (a welcome page
//   |                                                             |       when no project
//   +-------------------------------------------------------------+       is open)
//   | output of make / git / ... (LogPanel)                       |
//   +-------------------------------------------------------------+
#pragma once

#include "gui/pages.hpp"
#include "gui/project_context.hpp"
#include "modules/module.hpp"

#include <wx/frame.h>
#include <wx/app.h>

#include <memory>
#include <vector>

class wxListBox;
class wxMenu;
class wxNotebook;
class wxSimplebook;
class wxSplitterWindow;

namespace pgui {

class CommandRunner;
class LogPanel;

// The wxWidgets application: creates the main window.
class PguiApp : public wxApp {
public:
    // creates the main window; opens the directory given on the command line
    bool OnInit() override;
};

// The main window.
class MainFrame : public wxFrame {
public:
    // (const std::filesystem::path& open_dir)
    // builds the window; opens OPEN_DIR when it is not empty
    explicit MainFrame(const std::filesystem::path& open_dir);
    ~MainFrame() override;

    // (const std::filesystem::path& dir)
    // opens the project in DIR (offers to import a directory without project.pgui)
    void open_path(const std::filesystem::path& dir);

private:
    void build_menus();
    void build_toolbar();
    wxWindow* build_welcome(wxWindow* parent);

    // refreshes title, pages, menus after any change of the context
    void on_context_changed();
    void reload_pages();
    void rebuild_recent();

    // file actions
    void new_project();
    void open_project();
    void import_directory();
    void close_project();
    // stores every page into the project, validates and applies; false on error
    bool save();
    // asks to save unsaved changes; false when the user cancels
    bool maybe_save();

    // (const std::string& target)
    // saves if needed and runs `make TARGET`
    void make(const std::string& target);
    // runs `make run` in a terminal window
    void run_in_terminal();
    void open_in_editor(const std::filesystem::path& file);
    // (bool show) shows or hides the output panel
    void show_log(bool show);

    void on_close(wxCloseEvent& event);

    ProjectContext ctx_;
    std::vector<std::unique_ptr<ToolModule>> modules_;
    LogPanel* log_ = nullptr;
    std::unique_ptr<CommandRunner> runner_;

    wxSimplebook* book_ = nullptr;   // page 0: welcome, page 1: project tabs
    wxNotebook* tabs_ = nullptr;
    std::vector<ProjectPage*> pages_;
    // the pages of the tool modules (also in pages_)
    std::vector<ModulePage*> module_pages_;
    wxSplitterWindow* split_ = nullptr;
    // log height before it was hidden
    int log_height_ = 96;
    wxListBox* welcome_recent_ = nullptr;
    wxMenu* recent_menu_ = nullptr;
    // guards against re-entering on_context_changed while pages load
    bool refreshing_ = false;
    // ctx_.revision() the pages were last loaded for
    int loaded_revision_ = -1;
};

} // namespace pgui
