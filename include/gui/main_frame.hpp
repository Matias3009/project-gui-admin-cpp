// main_frame.hpp -- the main window and the GUI main loop (Dear ImGui on
// SDL3 + OpenGL 3).
//
//   +-------------------------------------------------------------+
//   | menu: File  Build  Project  Tools  View  Help               |
//   | toolbar: New Open Save | Build Run Terminal Test Clean Stop |
//   +-------------------------------------------------------------+
//   | Overview | Libraries | Build | Layout | Git | Editor | ...  |   <- tabs
//   |                                                             |      (a welcome page
//   |                                                             |       when no project
//   +-------------------------------------------------------------+       is open)
//   | output of make / git / ... (LogPanel)                       |
//   +-------------------------------------------------------------+
//   | status bar                                                  |
//   +-------------------------------------------------------------+
#pragma once

#include "gui/command_runner.hpp"
#include "gui/dialogs.hpp"
#include "gui/pages.hpp"
#include "gui/project_context.hpp"
#include "modules/module.hpp"

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace pgui {

// (int argc, char** argv)
// opens the window (a project directory or project.pgui may be given) and
// runs until it is closed; the exit status
int run_gui(int argc, char** argv);

// The main window.
class MainFrame {
public:
    // (const std::filesystem::path& open_dir)
    // sets up the state; opens OPEN_DIR at the first frame when not empty
    explicit MainFrame(const std::filesystem::path& open_dir);
    ~MainFrame();

    MainFrame(const MainFrame&) = delete;
    MainFrame& operator=(const MainFrame&) = delete;

    // draws one frame of the whole window
    void draw();

    // the window manager asks to close: may ask to save first
    void request_quit();

    // true once the window may close
    bool quit() const { return quit_; }

    // the window title ("* name - path - project-gui")
    std::string title() const;

    // true while a command runs (the main loop then wakes up more often)
    bool busy() const { return runner_.busy(); }

    // (const std::filesystem::path& dir)
    // opens the project in DIR (offers to import a directory without project.pgui)
    void open_path(const std::filesystem::path& dir);

private:
    void draw_menus();
    void draw_toolbar();
    void draw_welcome();
    void draw_tabs();
    void handle_shortcuts();

    // refreshes pages after any change of the context
    void on_context_changed();
    void reload_pages();

    // file actions
    void new_project();
    void open_project();
    void import_directory();
    void close_project();
    // stores every page into the project, validates and applies; false on error
    bool save();
    // (std::function<void()> then)
    // asks to save unsaved changes, then runs THEN (not when cancelled)
    void maybe_save(std::function<void()> then);
    // runs `make deps` (+ commits a bundle) after a project was created
    void after_create(const CreateOptions& opts);

    // (const std::string& target) saves if needed and runs `make TARGET`
    void make(const std::string& target);
    // runs `make run` in a terminal window
    void run_in_terminal();
    void open_in_editor(const std::filesystem::path& file);
    // (const std::string& name) applies and remembers the theme NAME
    void set_theme(const std::string& name);

    ProjectContext ctx_;
    std::vector<std::unique_ptr<ToolModule>> modules_;
    LogPanel log_;
    CommandRunner runner_{&log_};
    NewProjectDialog new_dialog_{ctx_};
    SettingsDialog settings_dialog_{ctx_.settings};

    std::vector<std::unique_ptr<ProjectPage>> pages_;
    // the tab to bring to front at the next frame (-1: none)
    int select_tab_ = -1;
    bool show_log_ = true;
    float log_height_ = 150;
    bool show_theme_editor_ = false, show_about_ = false;
    std::string status_;
    std::filesystem::path open_at_start_;
    bool quit_ = false;
    // ctx_.revision() the pages were last loaded for
    int loaded_revision_ = -1;
    bool refreshing_ = false;
};

} // namespace pgui
