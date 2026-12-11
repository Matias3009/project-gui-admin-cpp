// profile_runs.hpp -- perf recordings kept in .pgui/profile/<id>/.
//
// Each recording is a directory named after its start time
// (YYYYmmdd-HHMMSS) with:
//   meta.ini      program, arguments, git commit, duration, samples
//   perf.data     what perf record wrote
//   perf.script   its text form (perf script)
//   folded.txt    folded stacks (flamegraph.hpp)
//   flame.svg     the flame graph
// .pgui/profile/ is git-ignored by the generated .gitignore block.
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace pgui {

struct Project;

// One recording.
struct ProfileRun {
    // directory name, e.g. "20261204-153012"
    std::string id;
    std::filesystem::path dir;
    // program (relative to the root) and its arguments
    std::string program, args;
    // git commit at recording time ("" outside git) and whether the tree had changes
    std::string commit;
    bool dirty = false;
    // wall time of the run in seconds, samples in the flame graph
    double seconds = 0;
    long samples = 0;
    int frequency = 0;
    std::string callgraph;
    // "perf" or "callgrind"
    std::string tool = "perf";

    std::filesystem::path perf_data() const { return dir / "perf.data"; }
    std::filesystem::path script() const { return dir / "perf.script"; }
    std::filesystem::path folded() const { return dir / "folded.txt"; }
    std::filesystem::path flame() const { return dir / "flame.svg"; }
};

// Profiler settings ([profile] in project.pgui).
struct ProfileOptions {
    int frequency = 999;
    // perf --call-graph mode: fp, dwarf or lbr
    std::string callgraph = "fp";
    // program arguments (default: [build] run_args)
    std::string args;
    // stop the program after this many seconds (0 = let it end)
    int time_limit = 0;
};

// (const Project& p) ProfileOptions from P's [profile] section
ProfileOptions profile_options(const Project& p);

// (Project& p, const ProfileOptions& o) stores O in P's [profile] section
void set_profile_options(Project& p, const ProfileOptions& o);

// (const std::filesystem::path& root) ROOT/.pgui/profile
std::filesystem::path profile_dir(const std::filesystem::path& root);

// (const Project& p, const std::string& program, const std::string& args)
// creates the directory of a new recording (named after the current time)
// and fills in the program, arguments and git state
ProfileRun create_run(const Project& p, const std::string& program, const std::string& args);

// (const ProfileRun& r) writes r.dir/meta.ini
bool save_run(const ProfileRun& r);

// (const std::filesystem::path& dir) reads DIR/meta.ini
std::optional<ProfileRun> load_run(const std::filesystem::path& dir);

// (const std::filesystem::path& root) every recording, newest first
std::vector<ProfileRun> list_runs(const std::filesystem::path& root);

// (const ProfileRun& r) removes the recording's directory
bool delete_run(const ProfileRun& r);

// (const Project& p, const ProfileRun& r, const ProfileOptions& o)
// `perf record` of the run's program into r.perf_data()
std::string perf_record_command(const Project& p, const ProfileRun& r, const ProfileOptions& o);

// (const ProfileRun& r) `perf script` of the recording into r.script()
std::string perf_script_command(const ProfileRun& r);

// (const ProfileRun& r) interactive `perf report` (for a terminal)
std::string perf_report_command(const ProfileRun& r);

// (const Project& p, const std::string& program, const std::string& args) `perf stat -d`
std::string perf_stat_command(const Project& p, const std::string& program, const std::string& args);

// (const Project& p, const ProfileRun& r) callgrind run into r.dir/callgrind.out
std::string callgrind_command(const Project& p, const ProfileRun& r);

// (ProfileRun& r)
// folds r.script() into folded.txt, renders flame.svg and records the
// sample count in meta.ini; returns an error message, "" on success
std::string render_run(ProfileRun& r);

// (const ProfileRun& before, const ProfileRun& after, const std::filesystem::path& out)
// writes the differential flame graph of two recordings; error or ""
std::string render_comparison(const ProfileRun& before, const ProfileRun& after, const std::filesystem::path& out);

// value of /proc/sys/kernel/perf_event_paranoid, or -100 when unknown
int perf_event_paranoid();

// (int paranoid) why perf may not record, with the fix; "" when it can
std::string perf_permission_problem(int paranoid);

// (const std::string& perf_version_output)
// a message when `perf --version` printed the Debian wrapper's "perf not
// found for kernel" (or failed), "" when perf works
std::string perf_install_problem(const std::string& perf_version_output, int status);

} // namespace pgui
