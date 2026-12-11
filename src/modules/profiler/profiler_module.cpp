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
#include "gui/project_context.hpp"
#include "gui/widgets.hpp"
#include "modules/module.hpp"

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/listctrl.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/statbox.h>
#include <wx/textctrl.h>
#include <wx/time.h>
#include <wx/wrapsizer.h>

#include <memory>
#include <thread>

namespace pgui {

namespace fs = std::filesystem;

namespace {

wxString utf8(const std::string& s) { return wxString::FromUTF8(s); }

class ProfilerPanel : public wxPanel {
public:
    ProfilerPanel(wxWindow* parent, ProjectContext& ctx) : wxPanel(parent), ctx_(ctx)
    {
        auto* scroll = vscrolled(this);
        auto* col = new wxBoxSizer(wxVERTICAL);

        auto* rbox = section(scroll, "Record ([profile] in project.pgui)");
        wxWindow* rb = rbox->GetStaticBox();
        auto* grid = form_grid();
        auto* prow = new wxBoxSizer(wxHORIZONTAL);
        program_ = new wxChoice(rb, wxID_ANY);
        program_->SetMinSize(wxSize(100, -1));
        auto* refresh = new wxButton(rb, wxID_ANY, "Refresh", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
        prow->Add(program_, 1, wxRIGHT, 4);
        prow->Add(refresh, 0);
        grid->Add(new wxStaticText(rb, wxID_ANY, "Program"), 0, wxALIGN_CENTER_VERTICAL);
        grid->Add(prow, 1, wxEXPAND);
        args_ = new wxTextCtrl(rb, wxID_ANY);
        frequency_ = new wxSpinCtrl(rb, wxID_ANY, "999", wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 1, 20000, 999);
        frequency_->SetToolTip("Samples per second (perf record -F)");
        callgraph_ = new wxChoice(rb, wxID_ANY);
        callgraph_->Append(std::vector<wxString>{"fp (frame pointers, fast)", "dwarf (debug info, larger)",
                                                 "lbr (Intel only)"});
        limit_ = new wxSpinCtrl(rb, wxID_ANY, "0", wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 0, 36000, 0);
        limit_->SetToolTip("Stop the program after this many seconds (0: let it finish)");
        add_field(grid, rb, "Arguments", args_);
        add_field(grid, rb, "Frequency (Hz)", frequency_);
        add_field(grid, rb, "Call stacks", callgraph_);
        add_field(grid, rb, "Time limit (s)", limit_);
        rbox->Add(grid, 0, wxEXPAND | wxALL, 4);
        auto* row = button_row();
        record_ = new wxButton(rb, wxID_ANY, "Record + flame graph");
        record_->SetToolTip("Build the profile variant, run it under perf record, render and open the flame graph");
        auto* stat = new wxButton(rb, wxID_ANY, "perf stat");
        stat->SetToolTip("Counters (cycles, instructions, cache misses...) in the output panel");
        callgrind_ = new wxButton(rb, wxID_ANY, "Callgrind");
        callgrind_->SetToolTip("Exact call counts with valgrind --tool=callgrind (opens kcachegrind when installed)");
        for (wxButton* b : {record_, stat, callgrind_}) row->Add(b, 0, wxRIGHT | wxBOTTOM, 4);
        rbox->Add(row, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);
        status_ = new WrapText(rb, "", true);
        rbox->Add(status_, 0, wxEXPAND | wxALL, 4);
        col->Add(rbox, 0, wxEXPAND | wxALL, 4);

        auto* hbox = section(scroll, "Recordings (.pgui/profile/)");
        wxWindow* hb = hbox->GetStaticBox();
        runs_ = new wxListCtrl(hb, wxID_ANY, wxDefaultPosition, wxSize(-1, 150), wxLC_REPORT);
        runs_->AppendColumn("Date", wxLIST_FORMAT_LEFT, 120);
        runs_->AppendColumn("Program", wxLIST_FORMAT_LEFT, 110);
        runs_->AppendColumn("Samples", wxLIST_FORMAT_RIGHT, 70);
        runs_->AppendColumn("Time", wxLIST_FORMAT_RIGHT, 60);
        runs_->AppendColumn("Commit", wxLIST_FORMAT_LEFT, 90);
        runs_->AppendColumn("Arguments", wxLIST_FORMAT_LEFT, 160);
        hbox->Add(runs_, 0, wxEXPAND | wxALL, 4);
        auto* hrow = button_row();
        auto* open = new wxButton(hb, wxID_ANY, "Open flame graph");
        auto* report = new wxButton(hb, wxID_ANY, "perf report");
        report->SetToolTip("perf's own interactive report, in a terminal");
        auto* compare = new wxButton(hb, wxID_ANY, "Compare 2");
        compare->SetToolTip("Select two recordings: differential flame graph (red: grew, blue: shrank)");
        auto* del = new wxButton(hb, wxID_DELETE, "Delete");
        for (wxButton* b : {open, report, compare, del}) hrow->Add(b, 0, wxRIGHT | wxBOTTOM, 4);
        hbox->Add(hrow, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);
        col->Add(hbox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);

        scroll->SetSizer(col);
        auto* sizer = new wxBoxSizer(wxVERTICAL);
        sizer->Add(scroll, 1, wxEXPAND);
        SetSizer(sizer);

        refresh->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { load_targets(); });
        args_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { store(); });
        frequency_->Bind(wxEVT_SPINCTRL, [this](wxSpinEvent&) { store(); });
        limit_->Bind(wxEVT_SPINCTRL, [this](wxSpinEvent&) { store(); });
        callgraph_->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { store(); });
        program_->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) {
            if (auto t = target(); t && !loading_) {
                ctx_.project.set_extra("profile", "program", t->program);
                ctx_.mark_dirty();
            }
        });
        record_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { record(); });
        stat->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { perf_stat(); });
        callgrind_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { callgrind(); });
        open->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
            for (const auto& r : selected()) open_file(r.flame());
        });
        runs_->Bind(wxEVT_LIST_ITEM_ACTIVATED, [this](wxListEvent&) {
            for (const auto& r : selected()) open_file(r.flame());
        });
        report->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
            auto sel = selected();
            if (sel.empty()) return;
            ctx_.runner->launch(ctx_.settings.terminal_command(perf_report_command(sel.front()), false),
                                ctx_.project.root);
        });
        compare->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { compare_runs(); });
        del->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { delete_runs(); });
        project_changed();
    }

    ~ProfilerPanel() override
    {
        if (worker_.joinable()) worker_.join();
    }

    void project_changed()
    {
        bool open = ctx_.has_project();
        Enable(open);
        if (!open) {
            runs_->DeleteAllItems();
            status_->set_text("No project open.");
            return;
        }
        loading_ = true;
        ProfileOptions o = profile_options(ctx_.project);
        args_->ChangeValue(utf8(o.args));
        frequency_->SetValue(o.frequency);
        limit_->SetValue(o.time_limit);
        callgraph_->SetSelection(o.callgraph == "dwarf" ? 1 : o.callgraph == "lbr" ? 2 : 0);
        load_targets();
        loading_ = false;
        callgrind_->Enable(find_executable("valgrind").has_value());
        check_perf();
        load_runs();
    }

private:
    void check_perf()
    {
        std::string problem;
        if (!find_executable("perf")) {
            problem = perf_install_problem("", 1);
        } else {
            problem = perf_permission_problem(perf_event_paranoid());
            if (problem.empty() && perf_event_paranoid() == 2)
                status_->set_colour(wxNullColour);
        }
        perf_ok_ = problem.empty();
        if (!perf_ok_) {
            status_->set_text(utf8(problem));
            status_->set_colour(wxColour(190, 90, 0));
        } else {
            status_->set_text(perf_event_paranoid() == 2
                                  ? "perf records your own programs (user space; kernel frames need "
                                    "perf_event_paranoid <= 1). The program's output goes to the panel below."
                                  : "The program's output goes to the panel below.");
        }
    }

    void load_targets()
    {
        if (!ctx_.has_project()) return;
        targets_ = run_targets(ctx_.project, BuildVariant::Profile);
        bool was = loading_;
        loading_ = true;
        fill_targets(program_, targets_, ctx_.project.extra("profile", "program", ""));
        loading_ = was;
    }

    void load_runs()
    {
        runs_->DeleteAllItems();
        list_ = list_runs(ctx_.project.root);
        for (std::size_t i = 0; i < list_.size(); ++i) {
            const auto& r = list_[i];
            std::string date = r.id.size() >= 15 ? r.id.substr(0, 4) + "-" + r.id.substr(4, 2) + "-" + r.id.substr(6, 2) +
                                                       " " + r.id.substr(9, 2) + ":" + r.id.substr(11, 2) + ":" +
                                                       r.id.substr(13, 2)
                                                 : r.id;
            long row = runs_->InsertItem(static_cast<long>(i), utf8(date));
            runs_->SetItem(row, 1, utf8(fs::path(r.program).filename().string()));
            runs_->SetItem(row, 2, r.samples ? wxString::Format("%ld", r.samples) : wxString("-"));
            runs_->SetItem(row, 3, wxString::Format("%.1f s", r.seconds));
            runs_->SetItem(row, 4, utf8(r.commit + (r.dirty ? "+" : "")));
            runs_->SetItem(row, 5, utf8(r.tool == "callgrind" ? "(callgrind) " + r.args : r.args));
        }
    }

    std::vector<ProfileRun> selected() const
    {
        std::vector<ProfileRun> out;
        for (long i = runs_->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED); i != -1;
             i = runs_->GetNextItem(i, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED))
            if (static_cast<std::size_t>(i) < list_.size()) out.push_back(list_[static_cast<std::size_t>(i)]);
        return out;
    }

    const RunTarget* target() const
    {
        int i = program_->GetSelection();
        if (i < 0 || static_cast<std::size_t>(i) >= targets_.size()) return nullptr;
        return &targets_[static_cast<std::size_t>(i)];
    }

    ProfileOptions options() const
    {
        ProfileOptions o;
        o.args = trim(args_->GetValue().utf8_string());
        o.frequency = frequency_->GetValue();
        o.time_limit = limit_->GetValue();
        static const char* modes[] = {"fp", "dwarf", "lbr"};
        o.callgraph = modes[std::max(callgraph_->GetSelection(), 0)];
        return o;
    }

    void store()
    {
        if (loading_ || !ctx_.has_project()) return;
        set_profile_options(ctx_.project, options());
        ctx_.mark_dirty();
    }

    void open_file(const fs::path& f)
    {
        std::error_code ec;
        if (!fs::exists(f, ec)) {
            wxMessageBox("This recording has no flame graph.", "Profiler", wxOK | wxICON_INFORMATION, this);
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
            wxMessageBox(status_->GetLabel(), "Profiler", wxOK | wxICON_WARNING, this);
            return;
        }
        RunTarget tgt = *t;
        ProfileOptions o = options();
        record_->Disable();
        status_->set_text("Building the profile variant...");
        ctx_.runner->run(tgt.build, tgt.build, ctx_.project.root, [this, tgt, o](int status) {
            if (status != 0) return fail("The build failed: see the output.");
            auto run = std::make_shared<ProfileRun>(create_run(ctx_.project, tgt.program, o.args));
            run->frequency = o.frequency;
            run->callgraph = o.callgraph;
            save_run(*run);
            status_->set_text("Recording " + utf8(tgt.program) + "...");
            wxLongLong start = wxGetLocalTimeMillis();
            ctx_.runner->run("perf record", perf_record_command(ctx_.project, *run, o), ctx_.project.root,
                             [this, run, start](int) {
                                 run->seconds = (wxGetLocalTimeMillis() - start).ToDouble() / 1000.0;
                                 std::error_code ec;
                                 if (!fs::exists(run->perf_data(), ec)) {
                                     delete_run(*run);
                                     return fail("perf did not write any data: see the output.");
                                 }
                                 save_run(*run);
                                 status_->set_text("Reading the samples (perf script)...");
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
        status_->set_text("Rendering the flame graph...");
        if (worker_.joinable()) worker_.join();
        worker_ = std::thread([this, run]() {
            std::string error = render_run(*run);
            CallAfter([this, run, error]() {
                record_->Enable();
                load_runs();
                if (!error.empty()) {
                    status_->set_text(utf8(error));
                    return;
                }
                status_->set_text(wxString::Format("Recorded %ld samples in %.1f s: ", run->samples, run->seconds) +
                                  utf8(run->flame().lexically_relative(ctx_.project.root).string()));
                ctx_.log("profiler: " + run->flame().string());
                open_file(run->flame());
            });
        });
    }

    void fail(const wxString& msg)
    {
        record_->Enable();
        status_->set_text(msg);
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
            wxLongLong start = wxGetLocalTimeMillis();
            ctx_.runner->run("callgrind", callgrind_command(ctx_.project, *run), ctx_.project.root,
                             [this, run, start](int) {
                                 run->seconds = (wxGetLocalTimeMillis() - start).ToDouble() / 1000.0;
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
            wxMessageBox("Select exactly two recordings (Ctrl+click).", "Compare", wxOK | wxICON_INFORMATION, this);
            return;
        }
        // the list is newest first: compare older -> newer
        const ProfileRun& after = sel[0];
        const ProfileRun& before = sel[1];
        fs::path out = profile_dir(ctx_.project.root) / ("diff-" + before.id + "-" + after.id + ".svg");
        std::string err = render_comparison(before, after, out);
        if (!err.empty()) {
            wxMessageBox(utf8(err), "Compare", wxOK | wxICON_WARNING, this);
            return;
        }
        open_file(out);
    }

    void delete_runs()
    {
        auto sel = selected();
        if (sel.empty()) return;
        if (wxMessageBox(wxString::Format("Delete %zu recording(s) and their files?", sel.size()), "Delete",
                         wxYES_NO | wxICON_QUESTION, this) != wxYES)
            return;
        for (const auto& r : sel) delete_run(r);
        load_runs();
    }

    ProjectContext& ctx_;
    std::vector<RunTarget> targets_;
    std::vector<ProfileRun> list_;
    bool loading_ = false, perf_ok_ = false;
    std::thread worker_;
    wxChoice *program_, *callgraph_;
    wxTextCtrl* args_;
    wxSpinCtrl *frequency_, *limit_;
    wxButton *record_, *callgrind_;
    wxListCtrl* runs_;
    WrapText* status_;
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
    wxWindow* create_panel(wxWindow* parent, ProjectContext& ctx) override
    {
        panel_ = new ProfilerPanel(parent, ctx);
        return panel_;
    }
    void on_project_changed(ProjectContext&) override
    {
        if (panel_) panel_->project_changed();
    }

private:
    ProfilerPanel* panel_ = nullptr;
};

} // namespace

std::unique_ptr<ToolModule> make_profiler_module() { return std::make_unique<ProfilerModule>(); }

} // namespace pgui
