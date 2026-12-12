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
#include "gui/popups.hpp"
#include "gui/project_context.hpp"
#include "gui/widgets.hpp"
#include "modules/module.hpp"

#include <imgui.h>
#include <imgui_stdlib.h>

#include <cfloat>

namespace pgui {

namespace fs = std::filesystem;

namespace {

class DebuggerPanel {
public:
    explicit DebuggerPanel(ProjectContext& ctx) : ctx_(ctx) { project_changed(); }

    void project_changed()
    {
        if (!ctx_.has_project()) {
            status_ = "No project open.";
            targets_.clear();
            bps_.clear();
            return;
        }
        DebugOptions o = debug_options(ctx_.project);
        args_ = o.args;
        cwd_ = o.cwd;
        env_ = o.env;
        extra_ = o.extra;
        have_lldb_ = find_executable("lldb").has_value();
        debugger_ = o.debugger == "lldb" && have_lldb_ ? 1 : 0;
        lldb_configured_ = o.debugger == "lldb";
        bps_ = load_breakpoints(ctx_.project.root);
        bp_sel_ = -1;
        load_targets();
        std::vector<std::string> missing;
        for (const char* p : {"gdb", "valgrind"})
            if (!find_executable(p)) missing.push_back(p);
        status_ = missing.empty() ? "" : "Not installed: " + join(missing, ", ") +
                                             " (Debian: apt install gdb valgrind, Gentoo: "
                                             "dev-debug/gdb dev-debug/valgrind)";
    }

    void draw()
    {
        bool open = ctx_.has_project();
        ImGui::BeginDisabled(!open);

        // what to debug
        ui::section("Program");
        float refresh_w = ImGui::CalcTextSize("Refresh").x + ImGui::GetStyle().FramePadding.x * 2;
        ImGui::PushItemWidth(std::max(80.0f, ImGui::GetContentRegionAvail().x - refresh_w - ImGui::GetStyle().ItemSpacing.x));
        ImGui::BeginGroup();
        ImGui::BeginChild("program", ImVec2(ImGui::CalcItemWidth(), ImGui::GetFrameHeight()));
        if (ui::target_combo("##program", targets_, program_))
            if (const RunTarget* t = target()) {
                ctx_.project.set_extra("debug", "program", t->program);
                ctx_.mark_dirty();
            }
        ImGui::EndChild();
        ImGui::EndGroup();
        ImGui::PopItemWidth();
        ImGui::SameLine();
        if (ImGui::Button("Refresh")) load_targets();
        ui::hint("Executables are debugged from their debug build (-O0 -g3 + AddressSanitizer/UBSan, built first "
                 "by Debug); library projects list their examples.");

        // how
        ui::section("Run settings ([debug] in project.pgui)");
        if (ui::begin_form("run")) {
            ui::label("Arguments", "Program arguments, shell syntax (default: the run arguments of the Build tab)");
            if (ui::input("##args", args_)) store();
            ui::label("Working dir");
            if (ui::input("##cwd", cwd_, "project root")) store();
            ui::label("Environment");
            if (ui::input("##env", env_, "NAME=value NAME2=value")) store();
            ui::label("Debugger");
            ImGui::BeginDisabled(!have_lldb_ && !lldb_configured_);
            if (ui::combo("##debugger", debugger_, {"gdb", "lldb"})) store();
            ImGui::EndDisabled();
            ui::label("Its arguments");
            if (ui::input("##extra", extra_, "e.g. -tui")) store();
            ui::label("Debug in", "Saved in your settings (File > Settings); Emacs needs gdb");
            int frontend = ctx_.settings.debug_frontend == "emacs" ? 1 : 0;
            if (ui::combo("##frontend", frontend, {"A terminal window", "Emacs (M-x gdb, via emacsclient)"})) {
                ctx_.settings.debug_frontend = frontend == 1 ? "emacs" : "terminal";
                ctx_.settings.save();
            }
            ui::end_form();
        }

        // breakpoints
        ui::section("Breakpoints (.pgui/debug/breakpoints.gdb)");
        if (ImGui::BeginListBox("##bps", ImVec2(-FLT_MIN, ImGui::GetFrameHeightWithSpacing() * 4))) {
            for (std::size_t i = 0; i < bps_.size(); ++i) {
                ImGui::PushID(static_cast<int>(i));
                if (ImGui::Checkbox("##on", &bps_[i].enabled)) save_bps();
                ImGui::SameLine();
                if (ImGui::Selectable(bps_[i].location.c_str(), bp_sel_ == static_cast<int>(i)))
                    bp_sel_ = static_cast<int>(i);
                ImGui::PopID();
            }
            ImGui::EndListBox();
        }
        float bw = ImGui::CalcTextSize("AddRemove").x + ImGui::GetStyle().FramePadding.x * 4 +
                   ImGui::GetStyle().ItemSpacing.x * 2;
        ImGui::SetNextItemWidth(std::max(80.0f, ImGui::GetContentRegionAvail().x - bw));
        bool enter = ImGui::InputTextWithHint("##new_bp", "src/main.cpp:42  or  function name", &new_bp_,
                                              ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        if (ImGui::Button("Add") || enter) add_breakpoint();
        ImGui::SameLine();
        ImGui::BeginDisabled(bp_sel_ < 0 || static_cast<std::size_t>(bp_sel_) >= bps_.size());
        if (ImGui::Button("Remove")) {
            bps_.erase(bps_.begin() + bp_sel_);
            bp_sel_ = -1;
            save_bps();
        }
        ImGui::EndDisabled();

        // actions
        ui::section("Start");
        ui::ButtonRow row;
        if (row.button("Debug", "Build the debug variant, then start the debugger on it")) start_debug();
        if (row.button("Attach...", "Attach to a running process of the program")) start_attach();
        if (row.button("Core dump...", "Open a core dump of the program (coredumpctl, or a core file)")) open_core();
        if (row.button("Valgrind", "Build without sanitizers and run under valgrind memcheck (output below)"))
            run_valgrind();
        if (!status_.empty()) ui::hint(status_);
        ImGui::EndDisabled();
    }

private:
    void load_targets()
    {
        if (!ctx_.has_project()) return;
        targets_ = run_targets(ctx_.project, BuildVariant::Debug);
        program_ = ui::find_target(targets_, ctx_.project.extra("debug", "program", ""));
    }

    const RunTarget* target() const
    {
        if (program_ < 0 || static_cast<std::size_t>(program_) >= targets_.size()) return nullptr;
        return &targets_[static_cast<std::size_t>(program_)];
    }

    DebugOptions options() const
    {
        DebugOptions o;
        o.debugger = debugger_ == 1 ? "lldb" : "gdb";
        o.args = trim(args_);
        o.cwd = trim(cwd_);
        o.env = trim(env_);
        o.extra = trim(extra_);
        return o;
    }

    void store()
    {
        if (!ctx_.has_project()) return;
        set_debug_options(ctx_.project, options());
        ctx_.mark_dirty();
    }

    void save_bps() { save_breakpoints(ctx_.project.root, bps_); }

    void add_breakpoint()
    {
        std::string loc = trim(new_bp_);
        if (loc.empty() || !ctx_.has_project()) return;
        bps_.push_back({loc, true});
        new_bp_.clear();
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
        ui::message("Debugger", program + " is not installed.\n\nDebian: apt install " + program + "\nGentoo: emerge " +
                                    (program == "lldb" ? "llvm-core/lldb" : "dev-debug/" + program));
        return false;
    }

    void start_debug()
    {
        const RunTarget* t = target();
        if (!t || !ctx_.runner) return;
        DebugOptions o = options();
        if (!check(o.debugger)) return;
        RunTarget tgt = *t;
        status_ = "Building " + tgt.program + "...";
        ctx_.runner->run(tgt.build, tgt.build, ctx_.project.root, [this, tgt, o](int status) {
            if (status != 0) {
                status_ = "The build failed: see the output.";
                return;
            }
            status_ = "Started " + o.debugger + " on " + tgt.program + (emacs() ? " in Emacs." : " in a terminal.");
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
        RunTarget tgt = *t;
        auto pick = [this, tgt, o]() {
            std::string name = fs::path(tgt.program).filename().string();
            ProcessResult r = run_command("pgrep -a -f " + shell_quote(name));
            std::vector<std::string> items;
            std::vector<int> pids;
            for (const auto& line : split(r.output, '\n')) {
                std::string l = trim(line);
                if (l.empty() || l.find("pgrep") != std::string::npos) continue;
                try {
                    pids.push_back(std::stoi(l));
                    items.push_back(l);
                } catch (...) {
                }
            }
            if (pids.empty()) {
                ui::message("Attach", "No running process matches \"" + name + "\". Start the program first.");
                return;
            }
            ui::choose("Attach", "Attach the debugger to:", items, [this, pids, tgt, o](std::size_t i) {
                launch_debugger(attach_command(ctx_.project, pids[i], tgt.program, o, emacs()));
            });
        };
        if (std::string why = ptrace_problem(ptrace_scope()); !why.empty()) ui::confirm("Attach", why + "\n\nTry anyway?", pick);
        else pick();
    }

    void open_core()
    {
        const RunTarget* t = target();
        if (!t) return;
        DebugOptions o = options();
        if (!check(o.debugger)) return;
        RunTarget tgt = *t;
        std::string prog = (ctx_.project.root / tgt.program).string();
        if (find_executable("coredumpctl") && o.debugger == "gdb" && !emacs()) {
            ProcessResult r = run_command("coredumpctl list --no-pager --no-legend " + shell_quote(prog));
            std::vector<std::string> items, pids;
            for (const auto& line : split(r.output, '\n')) {
                auto w = split_words(line);
                // columns: weekday date time zone PID ...
                if (w.size() > 4) {
                    pids.push_back(w[4]);
                    items.push_back(trim(line));
                }
            }
            if (!pids.empty()) {
                ui::choose("Core dumps", "Open which core dump?", items, [this, pids](std::size_t i) {
                    ctx_.runner->launch(ctx_.settings.terminal_command("coredumpctl debug " + shell_quote(pids[i])),
                                        ctx_.project.root);
                });
                return;
            }
        }
        if (!find_executable("coredumpctl"))
            status_ = "No core dumps? Enable them with `ulimit -c unlimited` before running the program (or "
                      "install systemd-coredump).";
        ui::pick_file("Core file of " + tgt.program, (ctx_.project.root / "core").string(),
                      [this, tgt, o](const std::string& file) {
                          if (!file.empty())
                              launch_debugger(core_command(ctx_.project, tgt.program, file, o, emacs()));
                      });
    }

    void run_valgrind()
    {
        if (program_ < 0 || static_cast<std::size_t>(program_) >= targets_.size() || !check("valgrind")) return;
        std::size_t i = static_cast<std::size_t>(program_);
        // the same program from the build without sanitizers (tests: as they are)
        auto vtargets = run_targets(ctx_.project, BuildVariant::Valgrind);
        RunTarget t = i < vtargets.size() ? vtargets[i] : targets_[i];
        std::string cmd = valgrind_command(ctx_.project, t.program, options());
        ctx_.runner->run("build for valgrind", t.build, ctx_.project.root, [this, cmd](int status) {
            if (status == 0) ctx_.runner->run("valgrind", cmd, ctx_.project.root);
        });
        status_ = "valgrind runs without AddressSanitizer (they do not mix): output below.";
    }

    ProjectContext& ctx_;
    std::vector<RunTarget> targets_;
    std::vector<Breakpoint> bps_;
    int program_ = 0, debugger_ = 0, bp_sel_ = -1;
    bool have_lldb_ = false, lldb_configured_ = false;
    std::string args_, cwd_, env_, extra_, new_bp_, status_;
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
    void draw(ProjectContext& ctx) override
    {
        if (!panel_) panel_ = std::make_unique<DebuggerPanel>(ctx);
        panel_->draw();
    }
    void on_project_changed(ProjectContext&) override
    {
        if (panel_) panel_->project_changed();
    }

private:
    std::unique_ptr<DebuggerPanel> panel_;
};

} // namespace

std::unique_ptr<ToolModule> make_debugger_module() { return std::make_unique<DebuggerModule>(); }

} // namespace pgui
