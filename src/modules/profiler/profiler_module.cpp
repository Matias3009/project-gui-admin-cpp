// profiler_module.cpp -- the Profiler module: perf recordings of the profile
// build, flame graphs (built-in renderer, src/core/flamegraph.cpp), a
// history of recordings with differential comparisons, perf stat and
// callgrind.
//
// Recordings: src/core/profile_runs.cpp (unit-tested).
#include "core/process.hpp"
#include "core/profile_runs.hpp"
#include "core/strings.hpp"
#include "gui/command_runner.hpp"
#include "gui/gui_thread.hpp"
#include "gui/popups.hpp"
#include "gui/project_context.hpp"
#include "gui/widgets.hpp"
#include "modules/module.hpp"

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cstdio>
#include <memory>
#include <thread>

namespace pgui {

namespace fs = std::filesystem;

namespace {

using Clock = std::chrono::steady_clock;

double seconds_since(Clock::time_point start)
{
    return std::chrono::duration<double>(Clock::now() - start).count();
}

class ProfilerPanel {
public:
    explicit ProfilerPanel(ProjectContext& ctx) : ctx_(ctx) { project_changed(); }

    ~ProfilerPanel()
    {
        if (worker_.joinable()) worker_.join();
    }

    void project_changed()
    {
        if (!ctx_.has_project()) {
            list_.clear();
            selected_.clear();
            targets_.clear();
            status_ = "No project open.";
            status_warn_ = false;
            return;
        }
        ProfileOptions o = profile_options(ctx_.project);
        args_ = o.args;
        frequency_ = o.frequency;
        limit_ = o.time_limit;
        callgraph_ = o.callgraph == "dwarf" ? 1 : o.callgraph == "lbr" ? 2 : 0;
        load_targets();
        have_valgrind_ = find_executable("valgrind").has_value();
        check_perf();
        load_runs();
    }

    void draw()
    {
        bool open = ctx_.has_project();
        ImGui::BeginDisabled(!open);
        ui::section("Record ([profile] in project.pgui)");
        if (ui::begin_form("record")) {
            ui::label("Program");
            float refresh_w = ImGui::CalcTextSize("Refresh").x + ImGui::GetStyle().FramePadding.x * 2;
            ImGui::BeginChild("program", ImVec2(std::max(80.0f, ImGui::GetContentRegionAvail().x - refresh_w -
                                                                    ImGui::GetStyle().ItemSpacing.x),
                                                ImGui::GetFrameHeight()));
            if (ui::target_combo("##program", targets_, program_))
                if (const RunTarget* t = target()) {
                    ctx_.project.set_extra("profile", "program", t->program);
                    ctx_.mark_dirty();
                }
            ImGui::EndChild();
            ImGui::SameLine();
            if (ImGui::Button("Refresh")) load_targets();
            ui::label("Arguments");
            if (ui::input("##args", args_)) store();
            ui::label("Frequency (Hz)", "Samples per second (perf record -F)");
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::InputInt("##frequency", &frequency_, 100, 1000)) {
                frequency_ = std::clamp(frequency_, 1, 20000);
                store();
            }
            ui::label("Call stacks");
            if (ui::combo("##callgraph", callgraph_,
                          {"fp (frame pointers, fast)", "dwarf (debug info, larger)", "lbr (Intel only)"}))
                store();
            ui::label("Time limit (s)", "Stop the program after this many seconds (0: let it finish)");
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::InputInt("##limit", &limit_, 1, 10)) {
                limit_ = std::clamp(limit_, 0, 36000);
                store();
            }
            ui::end_form();
        }
        ui::ButtonRow row;
        if (row.button("Record + flame graph",
                       "Build the profile variant, run it under perf record, render and open the flame graph",
                       !recording_))
            record();
        if (row.button("perf stat", "Counters (cycles, instructions, cache misses...) in the output panel")) perf_stat();
        if (row.button("Callgrind",
                       "Exact call counts with valgrind --tool=callgrind (opens kcachegrind when installed)",
                       have_valgrind_))
            callgrind();
        if (!status_.empty()) ui::text_wrapped(status_, status_warn_ ? &ui::kWarning : nullptr);

        ui::section("Recordings (.pgui/profile/)");
        const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersOuter |
                                      ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable |
                                      ImGuiTableFlags_ScrollY;
        if (ImGui::BeginTable("runs", 6, flags, ImVec2(0, ImGui::GetTextLineHeightWithSpacing() * 9))) {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("Date", ImGuiTableColumnFlags_WidthStretch, 2.2f);
            ImGui::TableSetupColumn("Program", ImGuiTableColumnFlags_WidthStretch, 2);
            ImGui::TableSetupColumn("Samples", ImGuiTableColumnFlags_WidthStretch, 1.2f);
            ImGui::TableSetupColumn("Time", ImGuiTableColumnFlags_WidthStretch, 1);
            ImGui::TableSetupColumn("Commit", ImGuiTableColumnFlags_WidthStretch, 1.5f);
            ImGui::TableSetupColumn("Arguments", ImGuiTableColumnFlags_WidthStretch, 3);
            ImGui::TableHeadersRow();
            for (std::size_t i = 0; i < list_.size(); ++i) {
                const auto& r = list_[i];
                ImGui::PushID(static_cast<int>(i));
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                std::string date = r.id.size() >= 15 ? r.id.substr(0, 4) + "-" + r.id.substr(4, 2) + "-" +
                                                           r.id.substr(6, 2) + " " + r.id.substr(9, 2) + ":" +
                                                           r.id.substr(11, 2) + ":" + r.id.substr(13, 2)
                                                     : r.id;
                bool sel = selected_[i];
                if (ImGui::Selectable(date.c_str(), sel,
                                      ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick)) {
                    if (ImGui::GetIO().KeyCtrl) {
                        selected_[i] = !sel;
                    } else {
                        std::fill(selected_.begin(), selected_.end(), false);
                        selected_[i] = true;
                    }
                    if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) open_file(r.flame());
                }
                char buf[64];
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(fs::path(r.program).filename().string().c_str());
                ImGui::TableSetColumnIndex(2);
                if (r.samples) std::snprintf(buf, sizeof buf, "%ld", static_cast<long>(r.samples));
                else std::snprintf(buf, sizeof buf, "-");
                ImGui::TextUnformatted(buf);
                ImGui::TableSetColumnIndex(3);
                std::snprintf(buf, sizeof buf, "%.1f s", r.seconds);
                ImGui::TextUnformatted(buf);
                ImGui::TableSetColumnIndex(4);
                ImGui::TextUnformatted((r.commit + (r.dirty ? "+" : "")).c_str());
                ImGui::TableSetColumnIndex(5);
                ImGui::TextUnformatted((r.tool == "callgrind" ? "(callgrind) " + r.args : r.args).c_str());
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        ui::ButtonRow hrow;
        if (hrow.button("Open flame graph"))
            for (const auto& r : selected()) open_file(r.flame());
        if (hrow.button("perf report", "perf's own interactive report, in a terminal")) {
            auto sel = selected();
            if (!sel.empty())
                ctx_.runner->launch(ctx_.settings.terminal_command(perf_report_command(sel.front()), false),
                                    ctx_.project.root);
        }
        if (hrow.button("Compare 2", "Select two recordings (Ctrl+click): differential flame graph (red: grew, "
                                     "blue: shrank)"))
            compare_runs();
        if (hrow.button("Delete")) delete_runs();
        ImGui::EndDisabled();
    }

private:
    void check_perf()
    {
        std::string problem;
        if (!find_executable("perf")) problem = perf_install_problem("", 1);
        else problem = perf_permission_problem(perf_event_paranoid());
        perf_ok_ = problem.empty();
        status_warn_ = !perf_ok_;
        if (!perf_ok_) status_ = problem;
        else
            status_ = perf_event_paranoid() == 2
                          ? "perf records your own programs (user space; kernel frames need perf_event_paranoid "
                            "<= 1). The program's output goes to the panel below."
                          : "The program's output goes to the panel below.";
    }

    void load_targets()
    {
        if (!ctx_.has_project()) return;
        targets_ = run_targets(ctx_.project, BuildVariant::Profile);
        program_ = ui::find_target(targets_, ctx_.project.extra("profile", "program", ""));
    }

    void load_runs()
    {
        list_ = list_runs(ctx_.project.root);
        selected_.assign(list_.size(), false);
    }

    std::vector<ProfileRun> selected() const
    {
        std::vector<ProfileRun> out;
        for (std::size_t i = 0; i < list_.size() && i < selected_.size(); ++i)
            if (selected_[i]) out.push_back(list_[i]);
        return out;
    }

    const RunTarget* target() const
    {
        if (program_ < 0 || static_cast<std::size_t>(program_) >= targets_.size()) return nullptr;
        return &targets_[static_cast<std::size_t>(program_)];
    }

    ProfileOptions options() const
    {
        ProfileOptions o;
        o.args = trim(args_);
        o.frequency = frequency_;
        o.time_limit = limit_;
        static const char* modes[] = {"fp", "dwarf", "lbr"};
        o.callgraph = modes[std::clamp(callgraph_, 0, 2)];
        return o;
    }

    void store()
    {
        if (!ctx_.has_project()) return;
        set_profile_options(ctx_.project, options());
        ctx_.mark_dirty();
    }

    void open_file(const fs::path& f)
    {
        std::error_code ec;
        if (!fs::exists(f, ec)) {
            ui::message("Profiler", "This recording has no flame graph.");
            return;
        }
        ctx_.runner->launch("xdg-open " + shell_quote(f.string()), ctx_.project.root);
    }

    void record()
    {
        const RunTarget* t = target();
        if (!t || !ctx_.runner) return;
        check_perf();
        if (!perf_ok_) {
            ui::message("Profiler", status_);
            return;
        }
        RunTarget tgt = *t;
        ProfileOptions o = options();
        recording_ = true;
        status_warn_ = false;
        status_ = "Building the profile variant...";
        ctx_.runner->run(tgt.build, tgt.build, ctx_.project.root, [this, tgt, o](int status) {
            if (status != 0) return fail("The build failed: see the output.");
            auto run = std::make_shared<ProfileRun>(create_run(ctx_.project, tgt.program, o.args));
            run->frequency = o.frequency;
            run->callgraph = o.callgraph;
            save_run(*run);
            status_ = "Recording " + tgt.program + "...";
            Clock::time_point start = Clock::now();
            ctx_.runner->run("perf record", perf_record_command(ctx_.project, *run, o), ctx_.project.root,
                             [this, run, start](int) {
                                 run->seconds = seconds_since(start);
                                 std::error_code ec;
                                 if (!fs::exists(run->perf_data(), ec)) {
                                     delete_run(*run);
                                     return fail("perf did not write any data: see the output.");
                                 }
                                 save_run(*run);
                                 status_ = "Reading the samples (perf script)...";
                                 ctx_.runner->run("perf script", perf_script_command(*run), ctx_.project.root,
                                                  [this, run](int st) {
                                                      if (st != 0) return fail("perf script failed: see the output.");
                                                      render(run);
                                                  });
                             });
        });
    }

    // folding and rendering may take a while for long recordings: off the GUI thread
    void render(std::shared_ptr<ProfileRun> run)
    {
        status_ = "Rendering the flame graph...";
        if (worker_.joinable()) worker_.join();
        worker_ = std::thread([this, run]() {
            std::string error = render_run(*run);
            gui::post([this, run, error]() {
                recording_ = false;
                load_runs();
                if (!error.empty()) {
                    status_ = error;
                    return;
                }
                char buf[128];
                std::snprintf(buf, sizeof buf, "Recorded %ld samples in %.1f s: ", static_cast<long>(run->samples),
                              run->seconds);
                status_ = buf + run->flame().lexically_relative(ctx_.project.root).string();
                ctx_.log("profiler: " + run->flame().string());
                open_file(run->flame());
            });
        });
    }

    void fail(const std::string& msg)
    {
        recording_ = false;
        status_ = msg;
        load_runs();
    }

    void perf_stat()
    {
        const RunTarget* t = target();
        if (!t || !find_executable("perf")) return;
        RunTarget tgt = *t;
        std::string cmd = perf_stat_command(ctx_.project, tgt.program, options().args);
        ctx_.runner->run(tgt.build, tgt.build, ctx_.project.root, [this, cmd](int st) {
            if (st == 0) ctx_.runner->run("perf stat", cmd, ctx_.project.root);
        });
    }

    void callgrind()
    {
        const RunTarget* t = target();
        if (!t) return;
        RunTarget tgt = *t;
        std::string args = options().args;
        ctx_.runner->run(tgt.build, tgt.build, ctx_.project.root, [this, tgt, args](int st) {
            if (st != 0) return;
            auto run = std::make_shared<ProfileRun>(create_run(ctx_.project, tgt.program, args));
            run->tool = "callgrind";
            save_run(*run);
            Clock::time_point start = Clock::now();
            ctx_.runner->run("callgrind", callgrind_command(ctx_.project, *run), ctx_.project.root,
                             [this, run, start](int) {
                                 run->seconds = seconds_since(start);
                                 save_run(*run);
                                 load_runs();
                                 fs::path out = run->dir / "callgrind.out";
                                 if (find_executable("kcachegrind"))
                                     ctx_.runner->launch("kcachegrind " + shell_quote(out.string()), ctx_.project.root);
                                 else
                                     ctx_.log("callgrind: wrote " + out.string() +
                                              " (open it with kcachegrind or callgrind_annotate)");
                             });
        });
    }

    void compare_runs()
    {
        auto sel = selected();
        if (sel.size() != 2) {
            ui::message("Compare", "Select exactly two recordings (Ctrl+click).");
            return;
        }
        // the list is newest first: compare older -> newer
        const ProfileRun& after = sel[0];
        const ProfileRun& before = sel[1];
        fs::path out = profile_dir(ctx_.project.root) / ("diff-" + before.id + "-" + after.id + ".svg");
        std::string err = render_comparison(before, after, out);
        if (!err.empty()) {
            ui::message("Compare", err);
            return;
        }
        open_file(out);
    }

    void delete_runs()
    {
        auto sel = selected();
        if (sel.empty()) return;
        ui::confirm("Delete", "Delete " + std::to_string(sel.size()) + " recording(s) and their files?", [this, sel]() {
            for (const auto& r : sel) delete_run(r);
            load_runs();
        });
    }

    ProjectContext& ctx_;
    std::vector<RunTarget> targets_;
    std::vector<ProfileRun> list_;
    std::vector<bool> selected_;
    bool perf_ok_ = false, status_warn_ = false, recording_ = false, have_valgrind_ = false;
    std::thread worker_;
    int program_ = 0, callgraph_ = 0, frequency_ = 999, limit_ = 0;
    std::string args_, status_;
};

class ProfilerModule : public ToolModule {
public:
    std::string id() const override { return "profiler"; }
    std::string name() const override { return "Profiler"; }
    std::string summary() const override
    {
        return "Records the profile build with perf and shows where the time goes as a flame graph; keeps "
               "a history of recordings and compares two of them.";
    }
    std::vector<ToolRequirement> requirements() const override
    {
        return {
            {"perf", "samples call stacks", "linux-perf", "dev-util/perf", true},
            {"valgrind", "callgrind: exact call counts", "valgrind", "dev-debug/valgrind", false},
            {"kcachegrind", "views callgrind output", "kcachegrind", "kde-apps/kcachegrind", false},
        };
    }
    std::string settings_section() const override { return "profile"; }
    bool implemented() const override { return true; }
    void draw(ProjectContext& ctx) override
    {
        if (!panel_) panel_ = std::make_unique<ProfilerPanel>(ctx);
        panel_->draw();
    }
    void on_project_changed(ProjectContext&) override
    {
        if (panel_) panel_->project_changed();
    }

private:
    std::unique_ptr<ProfilerPanel> panel_;
};

} // namespace

std::unique_ptr<ToolModule> make_profiler_module() { return std::make_unique<ProfilerModule>(); }

} // namespace pgui
