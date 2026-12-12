// module.hpp -- plug-in point for the analysis / debugging / profiling tools.
//
// Every tool in the "Tools" tab is a ToolModule. A module:
//   * describes itself (id, name, summary) and the programs it needs
//     (requirements(): gdb, perf, bear...), which the GUI checks on PATH;
//   * draws its own page every frame with draw() (Dear ImGui, immediate
//     mode); the page gets the shared
//     ProjectContext (project, catalog, command runner, settings);
//   * is told when the open project changes (on_project_changed).
//
// The function graph (callgraph) is implemented and builds its own page.
// The debugger and profiler are PLACEHOLDERS (implemented() == false): they
// show their plan, the project settings they will read ([debug], [profile]
// in project.pgui), the setup steps that already work (make debug /
// profile) and a link to their implementation prompt in
// docs/prompts/<id>.md. To implement one, see docs/prompts/README.md.
//
// Adding a module: write a class deriving from ToolModule in
// src/modules/<id>/<id>_module.cpp and add one line to create_modules() in
// src/modules/registry.cpp.
#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace pgui {

class ProjectContext;
class PlaceholderPanel;

// A program a module needs, checked with find_executable().
struct ToolRequirement {
    // executable name looked up on PATH, e.g. "gdb"
    std::string program;
    // what the module uses it for
    std::string why;
    // install hints
    std::string debian, gentoo;
    // false when the module works without it (an alternative exists)
    bool required = true;
};

// A button on the module page that runs a shell command in the project
// directory through the command runner (setup steps such as `make compdb`).
struct ToolAction {
    // button label
    std::string label;
    // shell command, run in the project root
    std::string command;
    // tooltip
    std::string help;
};

// Base class of every tool module.
class ToolModule {
public:
    virtual ~ToolModule() = default;

    // stable id: the docs/prompts/<id>.md file and the menu entry use it
    virtual std::string id() const = 0;

    // name shown in the Tools tab and the Tools menu
    virtual std::string name() const = 0;

    // one paragraph: what the tool will do
    virtual std::string summary() const = 0;

    // programs it needs on PATH
    virtual std::vector<ToolRequirement> requirements() const = 0;

    // planned features, one per line, shown on placeholder pages
    virtual std::vector<std::string> planned_features() const { return {}; }

    // project.pgui section holding this module's settings ("" = none)
    virtual std::string settings_section() const { return {}; }

    // setup commands offered as buttons
    virtual std::vector<ToolAction> actions() const { return {}; }

    // false while the module is a placeholder
    virtual bool implemented() const { return false; }

    // (ProjectContext& ctx)
    // draws the module's page into the current window (every frame); the
    // default draws the placeholder page
    virtual void draw(ProjectContext& ctx);

    // (ProjectContext& ctx)
    // called after a project is opened, closed or saved; the default
    // refreshes the placeholder page
    virtual void on_project_changed(ProjectContext& ctx);

    // the design/implementation prompt for this module (may not exist)
    std::filesystem::path prompt_file() const;

private:
    // the page drawn by the default draw(), refreshed on changes
    std::shared_ptr<PlaceholderPanel> placeholder_;
};

// one instance of every module, in Tools-tab order
std::vector<std::unique_ptr<ToolModule>> create_modules();

} // namespace pgui
