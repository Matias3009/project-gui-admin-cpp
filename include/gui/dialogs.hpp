// dialogs.hpp -- the New Project and Settings dialogs (ImGui modal windows).
//
// open() starts showing a dialog; the main window calls draw() every frame
// at the top level. The dialog closes itself on OK or Cancel.
#pragma once

#include "gui/project_context.hpp"

#include <functional>
#include <string>
#include <vector>

namespace pgui {

// Asks everything create_project() needs: name, location, blank or template,
// language/kind (blank), toolchain, libraries and options.
class NewProjectDialog {
public:
    // (ProjectContext& ctx)
    explicit NewProjectDialog(ProjectContext& ctx) : ctx_(ctx) {}

    // (std::function<void(const CreateOptions&)> done)
    // shows the dialog with default values; DONE gets the choices after OK
    void open(std::function<void(const CreateOptions&)> done);

    // draws it (when open)
    void draw();

private:
    // the choices
    CreateOptions options() const;
    // the problem preventing OK, or ""
    std::string problem() const;

    ProjectContext& ctx_;
    std::function<void(const CreateOptions&)> done_;
    bool open_ = false, focus_name_ = false;
    std::string name_, description_, location_;
    bool blank_ = true;
    int template_ = 0, language_ = 1, kind_ = 0, toolchain_ = 0;
    std::string standard_ = "c++20";
    std::vector<bool> libraries_;
    std::string library_filter_;
    bool git_ = true, minidoc_ = true, sample_ = true, bundle_ = false;
    std::string error_;
};

// Editor, terminal, default paths and template directories.
class SettingsDialog {
public:
    // (Settings& settings) edits SETTINGS in place when OK is pressed
    explicit SettingsDialog(Settings& settings) : settings_(settings) {}

    // (std::function<void()> done) shows the dialog; DONE runs after OK
    void open(std::function<void()> done = {});

    // draws it (when open)
    void draw();

private:
    Settings& settings_;
    std::function<void()> done_;
    bool open_ = false;
    int preset_ = 0, frontend_ = 0, toolchain_ = 0;
    std::string editor_, editor_line_, terminal_, projects_dir_, template_dirs_;
    bool editor_terminal_ = false;
};

} // namespace pgui
