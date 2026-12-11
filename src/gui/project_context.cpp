// project_context.cpp -- open/close/apply of the shared project state.
#include "gui/project_context.hpp"

#include "core/editor.hpp"
#include "core/makefile_gen.hpp"
#include "core/paths.hpp"
#include "core/strings.hpp"
#include "gui/command_runner.hpp"

#include <wx/app.h>

#include <mutex>
#include <thread>

namespace pgui {

void ProjectContext::open(const std::filesystem::path& root)
{
    project = Project::load(root); // throws: the caller shows the error
    open_ = true;
    dirty_ = false;
    ++revision_;
    settings.add_recent(project.root);
    settings.save();
    if (on_changed) on_changed();
}

void ProjectContext::close()
{
    project = Project();
    open_ = false;
    dirty_ = false;
    ++revision_;
    if (on_changed) on_changed();
}

void ProjectContext::mark_dirty()
{
    if (dirty_ || !open_) return;
    dirty_ = true;
    if (on_changed) on_changed();
}

std::vector<std::string> ProjectContext::apply()
{
    if (!open_) return {};
    project.save();
    GenerateResult g = write_build_files(project, catalog);
    log("saved project.pgui; regenerated " + join(g.written, ", "));
    for (const auto& w : g.warnings) log("warning: " + w);
    refresh_compile_commands();
    dirty_ = false;
    ++revision_;
    if (on_changed) on_changed();
    return g.warnings;
}

void ProjectContext::refresh_compile_commands(bool force, std::function<void(bool)> done)
{
    if (!open_ || (!force && compile_commands_mode(project) != "auto")) return;
    // runs `make --eval` (and pkg-config through it): not on the GUI thread
    std::thread([p = project, cat = effective_catalog(), done]() {
        static std::mutex one_at_a_time;
        std::lock_guard<std::mutex> lock(one_at_a_time);
        CompdbResult r = write_compile_commands(p, cat);
        if (wxTheApp)
            wxTheApp->CallAfter([r, done]() {
                if (done) done(r.ok);
            });
    }).detach();
}

LibraryCatalog ProjectContext::effective_catalog() const
{
    return open_ ? catalog.with_project(project) : catalog;
}

void ProjectContext::reload_templates()
{
    auto dirs = template_dirs();
    for (const auto& d : settings.template_dirs) dirs.emplace_back(d);
    templates = discover_templates(dirs);
}

void ProjectContext::log(const std::string& message) const
{
    if (runner) runner->log()->append(wxString::FromUTF8(message) + "\n");
}

} // namespace pgui
