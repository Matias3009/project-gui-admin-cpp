// editor_module.cpp -- the Editor module: the user's code editor and what
// it needs from the project: compile_commands.json for clangd (Emacs
// eglot/lsp-mode, VS Code, Neovim...), .dir-locals.el for Emacs.
//
// Logic: src/core/editor.cpp (unit-tested). The editor itself is chosen in
// File > Settings (Settings::editor_preset).
#include "core/editor.hpp"
#include "core/process.hpp"
#include "core/strings.hpp"
#include "gui/command_runner.hpp"
#include "gui/dialogs.hpp"
#include "gui/project_context.hpp"
#include "gui/widgets.hpp"
#include "modules/module.hpp"

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/sizer.h>
#include <wx/statbox.h>
#include <wx/wrapsizer.h>

#include <thread>

namespace pgui {

namespace fs = std::filesystem;

namespace {

wxString utf8(const std::string& s) { return wxString::FromUTF8(s); }

class EditorPanel : public wxPanel {
public:
    EditorPanel(wxWindow* parent, ProjectContext& ctx) : wxPanel(parent), ctx_(ctx)
    {
        auto* scroll = vscrolled(this);
        auto* col = new wxBoxSizer(wxVERTICAL);

        // the editor
        auto* ebox = section(scroll, "Code editor");
        wxWindow* eb = ebox->GetStaticBox();
        editor_ = new WrapText(eb, "");
        ebox->Add(editor_, 0, wxEXPAND | wxALL, 4);
        auto* erow = button_row();
        auto* change = new wxButton(eb, wxID_ANY, "Choose editor...");
        auto* open = new wxButton(eb, wxID_ANY, "Open project in editor");
        erow->Add(change, 0, wxRIGHT | wxBOTTOM, 4);
        erow->Add(open, 0, wxRIGHT | wxBOTTOM, 4);
        ebox->Add(erow, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);
        col->Add(ebox, 0, wxEXPAND | wxALL, 4);

        // clangd
        auto* cbox = section(scroll, "clangd: compile_commands.json");
        wxWindow* cb = cbox->GetStaticBox();
        clangd_ = new WrapText(cb, "");
        compdb_ = new WrapText(cb, "");
        mode_ = new wxChoice(cb, wxID_ANY);
        mode_->Append(std::vector<wxString>{"Update automatically (on open and Save)", "Only when I ask"});
        mode_->SetMinSize(wxSize(80, -1));
        cbox->Add(clangd_, 0, wxEXPAND | wxALL, 4);
        cbox->Add(compdb_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
        cbox->Add(mode_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
        auto* crow = button_row();
        auto* gen = new wxButton(cb, wxID_ANY, "Generate now");
        gen->SetToolTip("From the flags of the project's Makefile; no bear needed");
        auto* bear = new wxButton(cb, wxID_ANY, "With bear (make compdb)");
        bear->SetToolTip("Records a full rebuild with bear");
        crow->Add(gen, 0, wxRIGHT | wxBOTTOM, 4);
        crow->Add(bear, 0, wxRIGHT | wxBOTTOM, 4);
        cbox->Add(crow, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);
        cbox->Add(new WrapText(cb,
                               "clangd finds compile_commands.json at the project root by itself: Emacs eglot "
                               "(M-x eglot, or eglot-ensure in c-mode hooks) and lsp-mode, VS Code's clangd "
                               "extension, Neovim's lspconfig, Kate's LSP client. After it changes, restart the "
                               "server (M-x eglot-reconnect) if completion still uses old flags.",
                               true),
                  0, wxEXPAND | wxALL, 4);
        col->Add(cbox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);

        // Emacs
        auto* mbox = section(scroll, "Emacs");
        wxWindow* mb = mbox->GetStaticBox();
        dirlocals_ = new WrapText(mb, "");
        mbox->Add(dirlocals_, 0, wxEXPAND | wxALL, 4);
        auto* mrow = button_row();
        auto* write_dl = new wxButton(mb, wxID_ANY, "Write .dir-locals.el");
        write_dl->SetToolTip("compile-command (M-x compile runs make), the M-x gdb command line, projectile commands");
        auto* dired = new wxButton(mb, wxID_ANY, "Open in Emacs (dired)");
        mrow->Add(write_dl, 0, wxRIGHT | wxBOTTOM, 4);
        mrow->Add(dired, 0, wxRIGHT | wxBOTTOM, 4);
        mbox->Add(mrow, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);
        gdb_in_emacs_ = new wxCheckBox(mb, wxID_ANY, "Debug inside Emacs (M-x gdb) instead of a terminal");
        mbox->Add(gdb_in_emacs_, 0, wxALL, 4);
        mbox->Add(new WrapText(mb,
                               "Files open through emacsclient; without a running server (M-x server-start, "
                               "or (server-start) in init.el) a new Emacs starts instead. In M-x gdb, "
                               "M-x gdb-many-windows shows locals, stack and breakpoints.",
                               true),
                  0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
        col->Add(mbox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);

        scroll->SetSizer(col);
        auto* sizer = new wxBoxSizer(wxVERTICAL);
        sizer->Add(scroll, 1, wxEXPAND);
        SetSizer(sizer);

        change->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
            SettingsDialog dlg(wxGetTopLevelParent(this), ctx_.settings);
            if (dlg.ShowModal() == wxID_OK) refresh();
        });
        open->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
            if (ctx_.has_project())
                ctx_.runner->launch(ctx_.settings.editor_command(ctx_.project.root), ctx_.project.root);
        });
        mode_->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
            if (loading_ || !ctx_.has_project()) return;
            ctx_.project.set_extra("editor", "compile_commands", mode_->GetSelection() == 1 ? "manual" : "auto");
            ctx_.mark_dirty();
        });
        gen->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
            compdb_->set_text("Writing compile_commands.json...");
            ctx_.refresh_compile_commands(true, [this](bool ok) {
                ctx_.log(ok ? "wrote compile_commands.json" : "could not write compile_commands.json");
                refresh();
            });
        });
        bear->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
            if (!ctx_.has_project()) return;
            ctx_.runner->run("make compdb", "make compdb", ctx_.project.root, [this](int) { refresh(); });
        });
        write_dl->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
            if (!ctx_.has_project()) return;
            std::string err = write_dir_locals(ctx_.project);
            ctx_.log(err.empty() ? "wrote .dir-locals.el" : err);
            refresh();
        });
        dired->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
            if (ctx_.has_project())
                ctx_.runner->launch("emacsclient -n -a emacs " + shell_quote(ctx_.project.root.string()),
                                    ctx_.project.root);
        });
        gdb_in_emacs_->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) {
            ctx_.settings.debug_frontend = gdb_in_emacs_->GetValue() ? "emacs" : "terminal";
            ctx_.settings.save();
        });
        refresh();
    }

    void refresh()
    {
        const EditorPreset* p = find_editor_preset(ctx_.settings.editor_preset);
        std::string cmd = ctx_.settings.editor.empty() ? "(automatic)" : ctx_.settings.editor;
        editor_->set_text(utf8("Editor: " + (p ? p->name : ctx_.settings.editor_preset) + "\nOpens files with: " +
                               cmd));
        gdb_in_emacs_->SetValue(ctx_.settings.debug_frontend == "emacs");
        bool open = ctx_.has_project();
        Enable(open);

        // clangd presence and version, asked once
        if (clangd_text_.empty()) {
            auto path = find_executable("clangd");
            if (!path) {
                clangd_text_ = "clangd is not installed (Debian: apt install clangd, Gentoo: llvm-core/clang).";
            } else {
                ProcessResult r = run_command("clangd --version");
                std::string first = split(r.output, '\n').empty() ? "" : trim(split(r.output, '\n')[0]);
                clangd_text_ = "clangd: " + path->string() + (first.empty() ? "" : "  (" + first + ")");
            }
        }
        clangd_->set_text(utf8(clangd_text_));
        if (!open) {
            compdb_->set_text("No project open.");
            dirlocals_->set_text("");
            return;
        }
        loading_ = true;
        mode_->SetSelection(compile_commands_mode(ctx_.project) == "manual" ? 1 : 0);
        loading_ = false;
        CompdbStatus st = compile_commands_status(ctx_.project, ctx_.effective_catalog());
        std::string s;
        if (!st.exists) {
            s = "compile_commands.json: missing.";
        } else {
            s = "compile_commands.json: " + std::to_string(st.entries) + " file(s)";
            if (st.missing) s += "; " + std::to_string(st.missing) + " source file(s) not listed yet";
            if (st.outdated) s += "; older than the project settings";
            if (!st.missing && !st.outdated) s += ", up to date";
        }
        compdb_->set_text(utf8(s));
        compdb_->set_colour(!st.exists || st.missing || st.outdated ? wxColour(190, 90, 0) : wxNullColour);
        auto dl = read_file(ctx_.project.root / ".dir-locals.el");
        dirlocals_->set_text(!dl ? ".dir-locals.el: none."
                                 : dl->rfind(kDirLocalsMarker, 0) == 0 ? ".dir-locals.el: written by project-gui."
                                                                       : ".dir-locals.el: your own (not touched).");
    }

private:
    ProjectContext& ctx_;
    bool loading_ = false;
    std::string clangd_text_;
    WrapText *editor_, *clangd_, *compdb_, *dirlocals_;
    wxChoice* mode_;
    wxCheckBox* gdb_in_emacs_;
};

class EditorModule : public ToolModule {
public:
    std::string id() const override { return "editor"; }
    std::string name() const override { return "Editor"; }
    std::string summary() const override
    {
        return "Your code editor and clangd: compile_commands.json kept up to date, .dir-locals.el for Emacs.";
    }
    std::vector<ToolRequirement> requirements() const override
    {
        return {{"clangd", "language server: completion, errors, navigation", "clangd", "llvm-core/clang", false}};
    }
    std::string settings_section() const override { return "editor"; }
    bool implemented() const override { return true; }
    wxWindow* create_panel(wxWindow* parent, ProjectContext& ctx) override
    {
        panel_ = new EditorPanel(parent, ctx);
        return panel_;
    }
    void on_project_changed(ProjectContext&) override
    {
        if (panel_) panel_->refresh();
    }

private:
    EditorPanel* panel_ = nullptr;
};

} // namespace

std::unique_ptr<ToolModule> make_editor_module() { return std::make_unique<EditorModule>(); }

} // namespace pgui
