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
#include "gui/project_context.hpp"
#include "gui/widgets.hpp"
#include "modules/module.hpp"

#include <imgui.h>

namespace pgui {

namespace fs = std::filesystem;

namespace {

class EditorPanel {
public:
    explicit EditorPanel(ProjectContext& ctx) : ctx_(ctx) { refresh(); }

    void draw()
    {
        bool open = ctx_.has_project();
        ui::section("Code editor");
        ui::text_wrapped(editor_);
        ui::ButtonRow erow;
        if (erow.button("Choose editor...") && ctx_.show_settings) ctx_.show_settings();
        if (erow.button("Open project in editor", nullptr, open))
            ctx_.runner->launch(ctx_.settings.editor_command(ctx_.project.root), ctx_.project.root);

        ui::section("clangd: compile_commands.json");
        ui::text_wrapped(clangd_);
        ui::text_wrapped(compdb_, compdb_warn_ ? &ui::kWarning : nullptr);
        ImGui::BeginDisabled(!open);
        int mode = manual_ ? 1 : 0;
        if (ui::combo("##mode", mode, {"Update automatically (on open and Save)", "Only when I ask"})) {
            manual_ = mode == 1;
            ctx_.project.set_extra("editor", "compile_commands", manual_ ? "manual" : "auto");
            ctx_.mark_dirty();
        }
        ImGui::EndDisabled();
        ui::ButtonRow crow;
        if (crow.button("Generate now", "From the flags of the project's Makefile; no bear needed", open)) {
            compdb_ = "Writing compile_commands.json...";
            ctx_.refresh_compile_commands(true, [this](bool ok) {
                ctx_.log(ok ? "wrote compile_commands.json" : "could not write compile_commands.json");
                refresh();
            });
        }
        if (crow.button("With bear (make compdb)", "Records a full rebuild with bear", open))
            ctx_.runner->run("make compdb", "make compdb", ctx_.project.root, [this](int) { refresh(); });
        ui::hint("clangd finds compile_commands.json at the project root by itself: Emacs eglot (M-x eglot, or "
                 "eglot-ensure in c-mode hooks) and lsp-mode, VS Code's clangd extension, Neovim's lspconfig, "
                 "Kate's LSP client. After it changes, restart the server (M-x eglot-reconnect) if completion "
                 "still uses old flags.");

        ui::section("Emacs");
        ui::text_wrapped(dirlocals_);
        ui::ButtonRow mrow;
        if (mrow.button("Write .dir-locals.el",
                        "compile-command (M-x compile runs make), the M-x gdb command line, projectile commands",
                        open)) {
            std::string err = write_dir_locals(ctx_.project);
            ctx_.log(err.empty() ? "wrote .dir-locals.el" : err);
            refresh();
        }
        if (mrow.button("Open in Emacs (dired)", nullptr, open))
            ctx_.runner->launch("emacsclient -n -a emacs " + shell_quote(ctx_.project.root.string()),
                                ctx_.project.root);
        bool gdb_in_emacs = ctx_.settings.debug_frontend == "emacs";
        if (ImGui::Checkbox("Debug inside Emacs (M-x gdb) instead of a terminal", &gdb_in_emacs)) {
            ctx_.settings.debug_frontend = gdb_in_emacs ? "emacs" : "terminal";
            ctx_.settings.save();
        }
        ui::hint("Files open through emacsclient; without a running server (M-x server-start, or "
                 "(server-start) in init.el) a new Emacs starts instead. In M-x gdb, M-x gdb-many-windows "
                 "shows locals, stack and breakpoints.");
    }

    void refresh()
    {
        const EditorPreset* p = find_editor_preset(ctx_.settings.editor_preset);
        std::string cmd = ctx_.settings.editor.empty() ? "(automatic)" : ctx_.settings.editor;
        editor_ = "Editor: " + (p ? p->name : ctx_.settings.editor_preset) + "\nOpens files with: " + cmd;

        // clangd presence and version, asked once
        if (clangd_.empty()) {
            auto path = find_executable("clangd");
            if (!path) {
                clangd_ = "clangd is not installed (Debian: apt install clangd, Gentoo: llvm-core/clang).";
            } else {
                ProcessResult r = run_command("clangd --version");
                auto lines = split(r.output, '\n');
                std::string first = lines.empty() ? "" : trim(lines[0]);
                clangd_ = "clangd: " + path->string() + (first.empty() ? "" : "  (" + first + ")");
            }
        }
        compdb_warn_ = false;
        if (!ctx_.has_project()) {
            compdb_ = "No project open.";
            dirlocals_.clear();
            return;
        }
        manual_ = compile_commands_mode(ctx_.project) == "manual";
        CompdbStatus st = compile_commands_status(ctx_.project, ctx_.effective_catalog());
        if (!st.exists) {
            compdb_ = "compile_commands.json: missing.";
        } else {
            compdb_ = "compile_commands.json: " + std::to_string(st.entries) + " file(s)";
            if (st.missing) compdb_ += "; " + std::to_string(st.missing) + " source file(s) not listed yet";
            if (st.outdated) compdb_ += "; older than the project settings";
            if (!st.missing && !st.outdated) compdb_ += ", up to date";
        }
        compdb_warn_ = !st.exists || st.missing || st.outdated;
        auto dl = read_file(ctx_.project.root / ".dir-locals.el");
        dirlocals_ = !dl ? ".dir-locals.el: none."
                         : dl->rfind(kDirLocalsMarker, 0) == 0 ? ".dir-locals.el: written by project-gui."
                                                               : ".dir-locals.el: your own (not touched).";
    }

private:
    ProjectContext& ctx_;
    std::string editor_, clangd_, compdb_, dirlocals_;
    bool compdb_warn_ = false, manual_ = false;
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
    void draw(ProjectContext& ctx) override
    {
        if (!panel_) panel_ = std::make_unique<EditorPanel>(ctx);
        panel_->draw();
    }
    void on_project_changed(ProjectContext&) override
    {
        if (panel_) panel_->refresh();
    }

private:
    std::unique_ptr<EditorPanel> panel_;
};

} // namespace

std::unique_ptr<ToolModule> make_editor_module() { return std::make_unique<EditorModule>(); }

} // namespace pgui
