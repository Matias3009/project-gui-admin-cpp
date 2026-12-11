// pages.hpp -- the tabs of the main window.
//
// Each tab is a ProjectPage: load() copies the project into the controls,
// store() copies the controls back into the project (called by Save), and
// any edit calls mark_dirty(). Pages never write files themselves except
// through ProjectContext::apply() or commands run by the CommandRunner.
//
//   Overview     name, language, toolchain, kind, standards, Makefile status, file tree
//   Libraries    the catalog with checkboxes, details, custom libraries, fetch
//   Build        flags, defines, run arguments, preview of .pgui/config.mk
//   Layout       directories (src, include, build, bin, lib, examples, tests, extra)
//   Git          status, commit, branches, remotes, log
//   Tools        the tool modules (call graph, debugger, profiler)
#pragma once

#include "gui/project_context.hpp"

#include <wx/panel.h>

#include <memory>
#include <vector>

class wxBookCtrlBase;
class wxButton;
class wxCheckBox;
class wxChoice;
class wxComboBox;
class wxListBox;
class wxListCtrl;
class wxListEvent;
class wxSearchCtrl;
class wxStaticText;
class wxTextCtrl;
class wxTreeCtrl;
class wxTreeEvent;

namespace pgui {

class WrapText;

class ToolModule;

// Base class of every tab.
class ProjectPage : public wxPanel {
public:
    // (wxWindow* parent, ProjectContext& ctx)
    ProjectPage(wxWindow* parent, ProjectContext& ctx);

    // copies the project into the controls (after open/apply)
    virtual void load() = 0;

    // copies the controls into ctx.project (before save)
    virtual void store() {}

    // tab label
    virtual wxString title() const = 0;

protected:
    // records an edit (ignored while load() runs)
    void mark_dirty();

    // (const std::string& target)
    // runs `make TARGET` in the project through the command runner
    void run_make(const std::string& target);

    ProjectContext& ctx_;
    // true while load() fills the controls, so their events are not edits
    bool loading_ = false;
};

// Name, language, toolchain, kind, standards, Makefile status and files.
class OverviewPage : public ProjectPage {
public:
    OverviewPage(wxWindow* parent, ProjectContext& ctx);
    void load() override;
    void store() override;
    wxString title() const override { return "Overview"; }

private:
    void refresh_tree();
    void refresh_makefile_status();
    void on_tree_activate(wxTreeEvent& event);

    wxTextCtrl *name_, *version_, *description_, *target_;
    WrapText *root_, *template_, *output_, *makefile_status_;
    wxChoice *language_, *toolchain_, *kind_;
    wxComboBox *c_std_, *cxx_std_;
    wxButton* repair_;
    wxTreeCtrl* tree_;
};

// The library catalog with checkboxes.
class LibrariesPage : public ProjectPage {
public:
    LibrariesPage(wxWindow* parent, ProjectContext& ctx);
    void load() override;
    wxString title() const override { return "Libraries"; }

private:
    void fill_list();
    void show_details(long row);
    void on_checked(wxListEvent& event, bool checked);
    void on_custom();
    void on_remove_custom();

    wxSearchCtrl* search_;
    wxChoice* category_;
    wxCheckBox* used_only_;
    wxListCtrl* list_;
    wxTextCtrl* details_;
    wxButton *remove_custom_, *fetch_;
    // library id of each list row
    std::vector<std::string> row_ids_;
};

// Compiler flags, defines, run arguments and the config.mk preview.
class BuildPage : public ProjectPage {
public:
    BuildPage(wxWindow* parent, ProjectContext& ctx);
    void load() override;
    void store() override;
    wxString title() const override { return "Build"; }

private:
    void refresh_preview();

    wxTextCtrl *warnings_, *optimize_, *debug_optimize_, *sanitizers_, *profile_optimize_;
    wxTextCtrl *defines_, *cppflags_, *cflags_, *cxxflags_, *ldflags_, *ldlibs_, *run_args_;
    wxTextCtrl* preview_;
};

// Directory layout.
class LayoutPage : public ProjectPage {
public:
    LayoutPage(wxWindow* parent, ProjectContext& ctx);
    void load() override;
    void store() override;
    wxString title() const override { return "Layout"; }

private:
    wxTextCtrl *src_, *include_, *build_, *bin_, *lib_, *examples_, *tests_;
    wxListBox *extra_, *include_extra_;
};

// git status / commit / branches / remotes / log.
class GitPage : public ProjectPage {
public:
    GitPage(wxWindow* parent, ProjectContext& ctx);
    void load() override;
    wxString title() const override { return "Git"; }

private:
    void refresh();
    void run_git(const std::string& title, const std::string& command);

    wxStaticText* state_;
    wxListCtrl* status_;
    wxTextCtrl* message_;
    wxListBox* log_;
    wxComboBox* branch_;
    wxTextCtrl *remote_name_, *remote_url_;
    wxStaticText* remotes_;
    wxButton *init_, *commit_;
};

// Hosts the pages of the tool modules.
// One tool module as a tab of its own (Editor, Graph, Debugger, Profiler).
class ModulePage : public ProjectPage {
public:
    // (wxWindow* parent, ProjectContext& ctx, ToolModule& module)
    // hosts the page MODULE creates
    ModulePage(wxWindow* parent, ProjectContext& ctx, ToolModule& module);
    // tells the module that the project changed
    void load() override;
    wxString title() const override;
    // the hosted module
    ToolModule& module() const { return module_; }

private:
    ToolModule& module_;
};

} // namespace pgui
