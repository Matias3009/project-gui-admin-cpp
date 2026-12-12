// pages.hpp -- the tabs of the main window.
//
// Each tab is a ProjectPage: load() copies the project into the page's
// fields, store() copies the fields back into the project (called by Save),
// draw() shows the page every frame, and any edit calls mark_dirty(). Pages
// never write files themselves except through ProjectContext::apply() or
// commands run by the CommandRunner.
//
//   Overview     name, language, toolchain, kind, standards, Makefile status, file tree
//   Libraries    the catalog with checkboxes, details, custom libraries, fetch
//   Build        flags, defines, run arguments, preview of .pgui/config.mk
//   Layout       directories (src, include, build, bin, lib, examples, tests, extra)
//   Git          status, commit, branches, remotes, log
//   (modules)    one tab per tool module (Editor, Graph, Debugger, Profiler)
#pragma once

#include "core/git.hpp"
#include "gui/project_context.hpp"

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace pgui {

class ToolModule;

// Base class of every tab.
class ProjectPage {
public:
    // (ProjectContext& ctx)
    explicit ProjectPage(ProjectContext& ctx) : ctx_(ctx) {}
    virtual ~ProjectPage() = default;

    // copies the project into the page (after open/apply)
    virtual void load() = 0;

    // copies the page into ctx.project (before save)
    virtual void store() {}

    // draws the page into the current window (every frame)
    virtual void draw() = 0;

    // tab label
    virtual std::string title() const = 0;

protected:
    // records an edit
    void mark_dirty();

    // (const std::string& target)
    // runs `make TARGET` in the project through the command runner
    void run_make(const std::string& target);

    // (const std::filesystem::path& file) opens FILE in the user's editor
    void open_in_editor(const std::filesystem::path& file);

    ProjectContext& ctx_;
};

// Name, language, toolchain, kind, standards, Makefile status and files.
class OverviewPage : public ProjectPage {
public:
    using ProjectPage::ProjectPage;
    void load() override;
    void store() override;
    void draw() override;
    std::string title() const override { return "Overview"; }

private:
    // a file or directory of the tree
    struct Node {
        std::string name;
        std::filesystem::path path;
        bool dir = false;
        std::vector<Node> children;
    };

    void refresh_tree();
    void refresh_makefile_status();
    void draw_tree(const std::vector<Node>& nodes, int depth);
    void draw_settings();

    std::string name_, version_, description_, target_, c_std_, cxx_std_;
    int language_ = 1, toolchain_ = 0, kind_ = 0;
    std::string root_, template_, output_;
    std::string makefile_status_;
    bool makefile_ok_ = true, can_repair_ = false;
    std::vector<Node> tree_;
    // open the source/include directories at the next frame
    bool expand_defaults_ = false;
    float files_width_ = 240;
};

// The library catalog with checkboxes.
class LibrariesPage : public ProjectPage {
public:
    explicit LibrariesPage(ProjectContext& ctx);
    ~LibrariesPage() override;
    void load() override;
    void draw() override;
    std::string title() const override { return "Libraries"; }

private:
    // one line of the table
    struct Row {
        std::string id, name, category, kind, status;
        bool checked = false, ok = true, used = false, known = true, custom = false;
    };

    void fill_list();
    void show_details(std::size_t row);
    void toggle(std::size_t row, bool checked);
    void remove_custom();

    std::string search_;
    int category_ = 0;
    std::vector<std::string> categories_;
    bool used_only_ = false;
    std::vector<Row> rows_;
    int selected_ = -1;
    std::string details_;
    float details_height_ = 110;
    bool refill_ = false;
    // the Custom library dialog
    class CustomLibraryDialog;
    std::unique_ptr<CustomLibraryDialog> custom_;
};

// Compiler flags, defines, run arguments and the config.mk preview.
class BuildPage : public ProjectPage {
public:
    using ProjectPage::ProjectPage;
    void load() override;
    void store() override;
    void draw() override;
    std::string title() const override { return "Build"; }

private:
    void refresh_preview();

    std::string warnings_, optimize_, debug_optimize_, sanitizers_, profile_optimize_;
    std::string defines_, cppflags_, cflags_, cxxflags_, ldflags_, ldlibs_, run_args_;
    std::string preview_;
};

// Directory layout.
class LayoutPage : public ProjectPage {
public:
    using ProjectPage::ProjectPage;
    void load() override;
    void store() override;
    void draw() override;
    std::string title() const override { return "Layout"; }

private:
    // (const char* id, std::vector<std::string>& list, int& selected, const char* prompt)
    void draw_list(const char* id, std::vector<std::string>& list, int& selected, const char* prompt);

    std::string src_, include_, build_, bin_, lib_, examples_, tests_;
    std::vector<std::string> extra_, include_extra_;
    int extra_sel_ = -1, include_sel_ = -1;
};

// git status / commit / branches / remotes / log.
class GitPage : public ProjectPage {
public:
    using ProjectPage::ProjectPage;
    void load() override;
    void draw() override;
    std::string title() const override { return "Git"; }

private:
    void refresh();
    void run_git(const std::string& title, const std::string& command);

    bool repo_ = false;
    std::string state_;
    std::vector<git::StatusEntry> status_;
    std::string message_;
    std::vector<std::string> log_, branches_, remotes_;
    std::string branch_, remote_name_ = "origin", remote_url_;
};

// One tool module as a tab of its own (Editor, Graph, Debugger, Profiler).
class ModulePage : public ProjectPage {
public:
    // (ProjectContext& ctx, ToolModule& module)
    ModulePage(ProjectContext& ctx, ToolModule& module) : ProjectPage(ctx), module_(module) {}
    // tells the module that the project changed
    void load() override;
    void draw() override;
    std::string title() const override;
    // the hosted module
    ToolModule& module() const { return module_; }

private:
    ToolModule& module_;
};

} // namespace pgui
