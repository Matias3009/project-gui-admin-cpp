// debugger_module.cpp -- the Debugger module: gdb or lldb on the debug build,
// in a terminal or inside Emacs (M-x gdb), with breakpoints, attach, core
// files and valgrind.
//
// Command lines are built in src/core/debug_launch.cpp (unit-tested); the
// programs per build variant come from src/core/run_targets.cpp.
#include "core/debug_launch.hpp"
#include "core/process.hpp"
#include "core/strings.hpp"
#include "gui/command_runner.hpp"
#include "gui/project_context.hpp"
#include "gui/widgets.hpp"
#include "modules/module.hpp"

#include <wx/button.h>
#include <wx/checklst.h>
#include <wx/choice.h>
#include <wx/choicdlg.h>
#include <wx/filedlg.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/statbox.h>
#include <wx/textctrl.h>
#include <wx/wrapsizer.h>

namespace pgui {

namespace fs = std::filesystem;

namespace {

wxString utf8(const std::string& s) { return wxString::FromUTF8(s); }

class DebuggerPanel : public wxPanel {
public:
    DebuggerPanel(wxWindow* parent, ProjectContext& ctx) : wxPanel(parent), ctx_(ctx)
    {
        auto* scroll = vscrolled(this);
        auto* col = new wxBoxSizer(wxVERTICAL);

        // what to debug
        auto* pbox = section(scroll, "Program");
        wxWindow* pb = pbox->GetStaticBox();
        auto* prow = new wxBoxSizer(wxHORIZONTAL);
        program_ = new wxChoice(pb, wxID_ANY);
        program_->SetMinSize(wxSize(120, -1));
        auto* refresh = new wxButton(pb, wxID_ANY, "Refresh", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        prow->Add(program_, 1, wxRIGHT, 4);
        prow->Add(refresh, 0);
        pbox->Add(prow, 0, wxEXPAND | wxALL, 4);
        pbox->Add(new WrapText(pb, "Executables are debugged from their debug build (-O0 -g3 + AddressSanitizer/"
                                   "UBSan, built first by Debug); library projects list their examples.",
                               true),
                  0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
        col->Add(pbox, 0, wxEXPAND | wxALL, 4);

        // how
        auto* rbox = section(scroll, "Run settings ([debug] in project.pgui)");
        wxWindow* rb = rbox->GetStaticBox();
        auto* grid = form_grid();
        args_ = new wxTextCtrl(rb, wxID_ANY);
        args_->SetToolTip("Program arguments, shell syntax (default: the run arguments of the Build tab)");
        cwd_ = new wxTextCtrl(rb, wxID_ANY);
        cwd_->SetHint("project root");
        env_ = new wxTextCtrl(rb, wxID_ANY);
        env_->SetHint("NAME=value NAME2=value");
        debugger_ = new wxChoice(rb, wxID_ANY);
        debugger_->Append(std::vector<wxString>{"gdb", "lldb"});
        extra_ = new wxTextCtrl(rb, wxID_ANY);
        extra_->SetHint("e.g. -tui");
        frontend_ = new wxChoice(rb, wxID_ANY);
        frontend_->Append(std::vector<wxString>{"A terminal window", "Emacs (M-x gdb, via emacsclient)"});
        frontend_->SetToolTip("Saved in your settings (File > Settings); Emacs needs gdb");
        add_field(grid, rb, "Arguments", args_);
        add_field(grid, rb, "Working dir", cwd_);
        add_field(grid, rb, "Environment", env_);
        add_field(grid, rb, "Debugger", debugger_);
        add_field(grid, rb, "Its arguments", extra_);
        add_field(grid, rb, "Debug in", frontend_);
        rbox->Add(grid, 0, wxEXPAND | wxALL, 4);
        col->Add(rbox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);

        // breakpoints
        auto* bbox = section(scroll, "Breakpoints (.pgui/debug/breakpoints.gdb)");
        wxWindow* bb = bbox->GetStaticBox();
        breakpoints_ = new wxCheckListBox(bb, wxID_ANY, wxDefaultPosition, wxSize(-1, 96));
        auto* addrow = new wxBoxSizer(wxHORIZONTAL);
        new_bp_ = new wxTextCtrl(bb, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxTE_PROCESS_ENTER);
        new_bp_->SetHint("src/main.cpp:42  or  function name");
        new_bp_->SetMinSize(wxSize(80, -1));
        auto* add = new wxButton(bb, wxID_ADD, "Add", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        auto* remove = new wxButton(bb, wxID_REMOVE, "Remove", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        addrow->Add(new_bp_, 1, wxRIGHT, 4);
        addrow->Add(add, 0, wxRIGHT, 4);
        addrow->Add(remove, 0);
        bbox->Add(breakpoints_, 0, wxEXPAND | wxALL, 4);
        bbox->Add(addrow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
        col->Add(bbox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);

        // actions
        auto* abox = section(scroll, "Start");
        wxWindow* ab = abox->GetStaticBox();
        auto* row = button_row();
        auto* debug = new wxButton(ab, wxID_ANY, "Debug");
        debug->SetToolTip("Build the debug variant, then start the debugger on it");
        auto* attach = new wxButton(ab, wxID_ANY, "Attach...");
        attach->SetToolTip("Attach to a running process of the program");
        auto* core = new wxButton(ab, wxID_ANY, "Core dump...");
        core->SetToolTip("Open a core dump of the program (coredumpctl, or a core file)");
        valgrind_ = new wxButton(ab, wxID_ANY, "Valgrind");
        valgrind_->SetToolTip("Build without sanitizers and run under valgrind memcheck (output below)");
        for (wxButton* b : {debug, attach, core, valgrind_}) row->Add(b, 0, wxRIGHT | wxBOTTOM, 4);
        abox->Add(row, 0, wxEXPAND | wxALL, 4);
        status_ = new WrapText(ab, "", true);
        abox->Add(status_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
        col->Add(abox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);

        scroll->SetSizer(col);
        auto* sizer = new wxBoxSizer(wxVERTICAL);
        sizer->Add(scroll, 1, wxEXPAND);
        SetSizer(sizer);

        refresh->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { load_targets(); });
        for (wxTextCtrl* t : {args_, cwd_, env_, extra_}) t->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { store(); });
        debugger_->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { store(); });
        frontend_->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
            ctx_.settings.debug_frontend = frontend_->GetSelection() == 1 ? "emacs" : "terminal";
            ctx_.settings.save();
        });
        program_->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
            if (auto t = target()) {
                ctx_.project.set_extra("debug", "program", t->program);
                if (!loading_) ctx_.mark_dirty();
            }
        });
        add->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { add_breakpoint(); });
        new_bp_->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) { add_breakpoint(); });
        remove->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
            int i = breakpoints_->GetSelection();
            if (i == wxNOT_FOUND) return;
            bps_.erase(bps_.begin() + i);
            save_bps();
        });
        breakpoints_->Bind(wxEVT_CHECKLISTBOX, [this](wxCommandEvent& e) {
            int i = e.GetInt();
            if (i >= 0 && static_cast<std::size_t>(i) < bps_.size()) {
                bps_[static_cast<std::size_t>(i)].enabled = breakpoints_->IsChecked(static_cast<unsigned>(i));
                save_bps();
            }
        });
        debug->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { start_debug(); });
        attach->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { start_attach(); });
        core->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { open_core(); });
        valgrind_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { run_valgrind(); });
        project_changed();
    }

    void project_changed()
    {
        bool open = ctx_.has_project();
        Enable(open);
        if (!open) {
            status_->set_text("No project open.");
            return;
        }
        loading_ = true;
        DebugOptions o = debug_options(ctx_.project);
        args_->ChangeValue(utf8(o.args));
        cwd_->ChangeValue(utf8(o.cwd));
        env_->ChangeValue(utf8(o.env));
        extra_->ChangeValue(utf8(o.extra));
        bool have_lldb = find_executable("lldb").has_value();
        debugger_->SetSelection(o.debugger == "lldb" && have_lldb ? 1 : 0);
        debugger_->Enable(have_lldb || o.debugger == "lldb");
        frontend_->SetSelection(ctx_.settings.debug_frontend == "emacs" ? 1 : 0);
        bps_ = load_breakpoints(ctx_.project.root);
        fill_bps();
        load_targets();
        loading_ = false;
        std::vector<std::string> missing;
        for (const char* p : {"gdb", "valgrind"})
            if (!find_executable(p)) missing.push_back(p);
        status_->set_text(missing.empty() ? "" : "Not installed: " + utf8(join(missing, ", ")) +
                                                     " (Debian: apt install gdb valgrind, Gentoo: "
                                                     "dev-debug/gdb dev-debug/valgrind)");
    }

private:
    void load_targets()
    {
        if (!ctx_.has_project()) return;
        targets_ = run_targets(ctx_.project, BuildVariant::Debug);
        bool was = loading_;
        loading_ = true;
        fill_targets(program_, targets_, ctx_.project.extra("debug", "program", ""));
        loading_ = was;
    }

    const RunTarget* target() const
    {
        int i = program_->GetSelection();
        if (i < 0 || static_cast<std::size_t>(i) >= targets_.size()) return nullptr;
        return &targets_[static_cast<std::size_t>(i)];
    }

    DebugOptions options() const
    {
        DebugOptions o;
        o.debugger = debugger_->GetSelection() == 1 ? "lldb" : "gdb";
        o.args = trim(args_->GetValue().utf8_string());
        o.cwd = trim(cwd_->GetValue().utf8_string());
        o.env = trim(env_->GetValue().utf8_string());
        o.extra = trim(extra_->GetValue().utf8_string());
        return o;
    }

    void store()
    {
        if (loading_ || !ctx_.has_project()) return;
        set_debug_options(ctx_.project, options());
        ctx_.mark_dirty();
    }

    void fill_bps()
    {
        breakpoints_->Clear();
        for (std::size_t i = 0; i < bps_.size(); ++i) {
            breakpoints_->Append(utf8(bps_[i].location));
            breakpoints_->Check(static_cast<unsigned>(i), bps_[i].enabled);
        }
    }

    void save_bps()
    {
        save_breakpoints(ctx_.project.root, bps_);
        fill_bps();
    }

    void add_breakpoint()
    {
        std::string loc = trim(new_bp_->GetValue().utf8_string());
        if (loc.empty() || !ctx_.has_project()) return;
        bps_.push_back({loc, true});
        new_bp_->Clear();
        save_bps();
    }

    bool emacs() const { return ctx_.settings.debug_frontend == "emacs" && options().debugger == "gdb"; }

    // runs COMMAND (a debugger) in a terminal or in Emacs
    void launch_debugger(const std::string& command)
    {
        const fs::path& root = ctx_.project.root;
        std::string cmd = emacs() ? emacs_gdb_command(root, command) : ctx_.settings.terminal_command(command);
        ctx_.log("debugger: " + command);
        ctx_.runner->launch(cmd, root);
    }

    bool check(const std::string& program)
    {
        if (find_executable(program)) return true;
        wxMessageBox(utf8(program + " is not installed.\n\nDebian: apt install " + program + "\nGentoo: emerge " +
                          (program == "lldb" ? "llvm-core/lldb" : "dev-debug/" + program)),
                     "Debugger", wxOK | wxICON_WARNING, this);
        return false;
    }

    void start_debug()
    {
        const RunTarget* t = target();
        if (!t || !ctx_.runner) return;
        DebugOptions o = options();
        if (!check(o.debugger)) return;
        RunTarget tgt = *t;
        status_->set_text("Building " + utf8(tgt.program) + "...");
        ctx_.runner->run(tgt.build, tgt.build, ctx_.project.root, [this, tgt, o](int status) {
            if (status != 0) {
                status_->set_text("The build failed: see the output.");
                return;
            }
            status_->set_text("Started " + utf8(o.debugger) + " on " + utf8(tgt.program) +
                              (emacs() ? " in Emacs." : " in a terminal."));
            launch_debugger(debugger_command(ctx_.project, tgt.program, o, emacs()));
            load_targets();
        });
    }

    void start_attach()
    {
        const RunTarget* t = target();
        if (!t) return;
        DebugOptions o = options();
        if (!check(o.debugger)) return;
        if (std::string why = ptrace_problem(ptrace_scope()); !why.empty())
            if (wxMessageBox(utf8(why + "\n\nTry anyway?"), "Attach", wxYES_NO | wxICON_WARNING, this) != wxYES)
                return;
        std::string name = fs::path(t->program).filename().string();
        ProcessResult r = run_command("pgrep -a -f " + shell_quote(name));
        wxArrayString items;
        std::vector<int> pids;
        for (const auto& line : split(r.output, '\n')) {
            std::string l = trim(line);
            if (l.empty() || l.find("pgrep") != std::string::npos) continue;
            try {
                pids.push_back(std::stoi(l));
                items.push_back(utf8(l));
            } catch (...) {
            }
        }
        if (pids.empty()) {
            wxMessageBox(utf8("No running process matches \"" + name + "\". Start the program first."), "Attach",
                         wxOK | wxICON_INFORMATION, this);
            return;
        }
        wxSingleChoiceDialog dlg(this, "Attach the debugger to:", "Attach", items);
        if (dlg.ShowModal() != wxID_OK) return;
        int pid = pids[static_cast<std::size_t>(dlg.GetSelection())];
        launch_debugger(attach_command(ctx_.project, pid, t->program, o, emacs()));
    }

    void open_core()
    {
        const RunTarget* t = target();
        if (!t) return;
        DebugOptions o = options();
        if (!check(o.debugger)) return;
        std::string prog = (ctx_.project.root / t->program).string();
        if (find_executable("coredumpctl") && o.debugger == "gdb" && !emacs()) {
            ProcessResult r = run_command("coredumpctl list --no-pager --no-legend " + shell_quote(prog));
            wxArrayString items;
            std::vector<std::string> pids;
            for (const auto& line : split(r.output, '\n')) {
                auto w = split_words(line);
                // columns: weekday date time zone PID ...
                if (w.size() > 4) {
                    pids.push_back(w[4]);
                    items.push_back(utf8(trim(line)));
                }
            }
            if (!pids.empty()) {
                wxSingleChoiceDialog dlg(this, "Open which core dump?", "Core dumps", items);
                if (dlg.ShowModal() != wxID_OK) return;
                std::string pid = pids[static_cast<std::size_t>(dlg.GetSelection())];
                ctx_.runner->launch(ctx_.settings.terminal_command("coredumpctl debug " + shell_quote(pid)),
                                    ctx_.project.root);
                return;
            }
        }
        wxFileDialog dlg(this, "Core file of " + utf8(t->program), utf8(ctx_.project.root.string()), "core",
                         "All files|*", wxFD_OPEN | wxFD_FILE_MUST_EXIST);
        if (dlg.ShowModal() != wxID_OK) {
            if (!find_executable("coredumpctl"))
                status_->set_text("No core dumps? Enable them with `ulimit -c unlimited` before running the "
                                  "program (or install systemd-coredump).");
            return;
        }
        launch_debugger(core_command(ctx_.project, t->program, dlg.GetPath().utf8_string(), o, emacs()));
    }

    void run_valgrind()
    {
        int i = program_->GetSelection();
        if (i < 0 || static_cast<std::size_t>(i) >= targets_.size() || !check("valgrind")) return;
        // the same program from the build without sanitizers (tests: as they are)
        auto vtargets = run_targets(ctx_.project, BuildVariant::Valgrind);
        RunTarget t = static_cast<std::size_t>(i) < vtargets.size() ? vtargets[static_cast<std::size_t>(i)]
                                                                    : targets_[static_cast<std::size_t>(i)];
        DebugOptions o = options();
        std::string cmd = valgrind_command(ctx_.project, t.program, o);
        ctx_.runner->run("build for valgrind", t.build, ctx_.project.root, [this, cmd](int status) {
            if (status == 0) ctx_.runner->run("valgrind", cmd, ctx_.project.root);
        });
        status_->set_text("valgrind runs without AddressSanitizer (they do not mix): output below.");
    }

    ProjectContext& ctx_;
    std::vector<RunTarget> targets_;
    std::vector<Breakpoint> bps_;
    bool loading_ = false;
    wxChoice *program_, *debugger_, *frontend_;
    wxTextCtrl *args_, *cwd_, *env_, *extra_, *new_bp_;
    wxCheckListBox* breakpoints_;
    wxButton* valgrind_;
    WrapText* status_;
};

class DebuggerModule : public ToolModule {
public:
    std::string id() const override { return "debugger"; }
    std::string name() const override { return "Debugger"; }
    std::string summary() const override
    {
        return "Starts gdb (or lldb) on the debug build in a terminal or in Emacs, with the project's "
               "gdbinit, breakpoints, arguments and environment; attaches to processes, opens core "
               "dumps, runs valgrind.";
    }
    std::vector<ToolRequirement> requirements() const override
    {
        return {
            {"gdb", "the GNU debugger", "gdb", "dev-debug/gdb", true},
            {"lldb", "alternative debugger (LLVM)", "lldb", "llvm-core/lldb", false},
            {"coredumpctl", "lists core dumps (systemd)", "systemd-coredump", "sys-apps/systemd", false},
            {"valgrind", "memcheck runs", "valgrind", "dev-debug/valgrind", false},
        };
    }
    std::string settings_section() const override { return "debug"; }
    bool implemented() const override { return true; }
    wxWindow* create_panel(wxWindow* parent, ProjectContext& ctx) override
    {
        panel_ = new DebuggerPanel(parent, ctx);
        return panel_;
    }
    void on_project_changed(ProjectContext&) override
    {
        if (panel_) panel_->project_changed();
    }

private:
    DebuggerPanel* panel_ = nullptr;
};

} // namespace

std::unique_ptr<ToolModule> make_debugger_module() { return std::make_unique<DebuggerModule>(); }

} // namespace pgui
