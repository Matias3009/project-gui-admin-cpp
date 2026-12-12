// project_context.hpp -- the state shared by the main window, its pages and
// the tool modules.
//
// There is at most one open project. Pages edit `project` in memory and call
// mark_dirty(); MainFrame::save() then asks every page to store() its
// controls, writes project.pgui and regenerates .pgui/*.mk through apply().
#pragma once

#include "core/library_catalog.hpp"
#include "core/project.hpp"
#include "core/settings.hpp"
#include "core/templates.hpp"

#include <functional>
#include <string>
#include <vector>

namespace pgui {

class CommandRunner;

// Everything a page or module may need.
class ProjectContext {
public:
    // the open project (valid only when has_project())
    Project project;
    // data/libraries.ini (without the project's custom libraries)
    LibraryCatalog catalog;
    // user preferences
    Settings settings;
    // templates from every template directory
    std::vector<Template> templates;
    // runs make/git/... asynchronously and shows the output (owned by MainFrame)
    CommandRunner* runner = nullptr;

    // true when a project is open
    bool has_project() const { return open_; }

    // true when the in-memory project differs from project.pgui
    bool dirty() const { return dirty_; }

    // incremented by open(), close() and apply(): pages reload when it changes
    // (a mere mark_dirty() does not change it, so edits are not overwritten)
    int revision() const { return revision_; }

    // (const std::filesystem::path& root)
    // loads ROOT/project.pgui; throws on error
    void open(const std::filesystem::path& root);

    // forgets the open project
    void close();

    // records that the project was edited (updates the window title)
    void mark_dirty();

    // writes project.pgui and regenerates the build files; returns the
    // generator's warnings (also printed in the log)
    std::vector<std::string> apply();

    // (bool force)
    // rewrites compile_commands.json (for clangd) in a background thread when
    // [editor] compile_commands = auto, or always with FORCE; DONE runs on
    // the GUI thread afterwards
    void refresh_compile_commands(bool force = false, std::function<void(bool ok)> done = {});

    // the catalog plus this project's [library.X] entries
    LibraryCatalog effective_catalog() const;

    // reloads the templates (after the template dirs setting changed)
    void reload_templates();

    // (const std::string& message)
    // prints MESSAGE in the log panel
    void log(const std::string& message) const;

    // called after open/close/apply and when dirty changes (MainFrame refreshes)
    std::function<void()> on_changed;

    // opens File > Settings (set by MainFrame; used by the Editor module)
    std::function<void()> show_settings;

private:
    bool open_ = false;
    bool dirty_ = false;
    int revision_ = 0;
};

} // namespace pgui
