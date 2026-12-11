// profile_runs.cpp -- recordings, perf command lines and permissions.
#include "core/profile_runs.hpp"

#include "core/flamegraph.hpp"
#include "core/ini.hpp"
#include "core/process.hpp"
#include "core/project.hpp"
#include "core/strings.hpp"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace pgui {

namespace fs = std::filesystem;

namespace {

int to_int(const std::string& s, int def)
{
    try {
        return std::stoi(s);
    } catch (...) {
        return def;
    }
}

std::string absolute(const Project& p, const std::string& rel)
{
    fs::path f(rel);
    return (f.is_absolute() ? f : p.root / f).lexically_normal().string();
}

} // namespace

ProfileOptions profile_options(const Project& p)
{
    ProfileOptions o;
    o.frequency = std::clamp(to_int(p.extra("profile", "frequency", "999"), 999), 1, 100000);
    o.callgraph = p.extra("profile", "callgraph", "fp");
    if (o.callgraph != "dwarf" && o.callgraph != "lbr") o.callgraph = "fp";
    o.args = p.extra("profile", "run_args", p.run_args);
    o.time_limit = std::max(0, to_int(p.extra("profile", "time_limit", "0"), 0));
    return o;
}

void set_profile_options(Project& p, const ProfileOptions& o)
{
    p.set_extra("profile", "frequency", std::to_string(o.frequency));
    p.set_extra("profile", "callgraph", o.callgraph);
    p.set_extra("profile", "run_args", o.args);
    p.set_extra("profile", "time_limit", std::to_string(o.time_limit));
}

fs::path profile_dir(const fs::path& root) { return root / ".pgui" / "profile"; }

ProfileRun create_run(const Project& p, const std::string& program, const std::string& args)
{
    std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y%m%d-%H%M%S", std::localtime(&now));
    ProfileRun r;
    r.id = buf;
    std::error_code ec;
    for (int n = 2; fs::exists(profile_dir(p.root) / r.id, ec); ++n) r.id = std::string(buf) + "-" + std::to_string(n);
    r.dir = profile_dir(p.root) / r.id;
    fs::create_directories(r.dir, ec);
    r.program = program;
    r.args = args;
    if (fs::exists(p.root / ".git", ec)) {
        ProcessResult c = run_command("git rev-parse --short HEAD", p.root);
        if (c.ok()) r.commit = trim(c.output);
        ProcessResult st = run_command("git status --porcelain --untracked-files=no", p.root);
        r.dirty = st.ok() && !trim(st.output).empty();
    }
    return r;
}

bool save_run(const ProfileRun& r)
{
    Ini ini;
    ini.set("run", "program", r.program);
    ini.set("run", "args", r.args);
    ini.set("run", "tool", r.tool);
    ini.set("run", "commit", r.commit);
    ini.set("run", "dirty", r.dirty ? "true" : "false");
    char secs[32];
    std::snprintf(secs, sizeof secs, "%.2f", r.seconds);
    ini.set("run", "seconds", secs);
    ini.set("run", "samples", std::to_string(r.samples));
    ini.set("run", "frequency", std::to_string(r.frequency));
    ini.set("run", "callgraph", r.callgraph);
    return ini.save(r.dir / "meta.ini");
}

std::optional<ProfileRun> load_run(const fs::path& dir)
{
    auto ini = Ini::load(dir / "meta.ini");
    if (!ini) return std::nullopt;
    ProfileRun r;
    r.id = dir.filename().string();
    r.dir = dir;
    r.program = ini->get("run", "program");
    r.args = ini->get("run", "args");
    r.tool = ini->get("run", "tool", "perf");
    r.commit = ini->get("run", "commit");
    r.dirty = ini->get_bool("run", "dirty", false);
    try {
        r.seconds = std::stod(ini->get("run", "seconds", "0"));
        r.samples = std::stol(ini->get("run", "samples", "0"));
    } catch (...) {
    }
    r.frequency = to_int(ini->get("run", "frequency", "0"), 0);
    r.callgraph = ini->get("run", "callgraph");
    return r;
}

std::vector<ProfileRun> list_runs(const fs::path& root)
{
    std::vector<ProfileRun> out;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(profile_dir(root), ec))
        if (e.is_directory())
            if (auto r = load_run(e.path())) out.push_back(std::move(*r));
    std::sort(out.begin(), out.end(), [](const ProfileRun& a, const ProfileRun& b) { return a.id > b.id; });
    return out;
}

bool delete_run(const ProfileRun& r)
{
    std::error_code ec;
    // refuse anything that is not a recording directory
    if (r.dir.empty() || r.dir.parent_path().filename() != "profile" || !fs::exists(r.dir / "meta.ini", ec))
        return false;
    fs::remove_all(r.dir, ec);
    return !ec;
}

std::string perf_record_command(const Project& p, const ProfileRun& r, const ProfileOptions& o)
{
    std::string cmd = "perf record -F " + std::to_string(o.frequency) + " --call-graph " + o.callgraph + " -o " +
                      shell_quote(r.perf_data().string()) + " -- " + shell_quote(absolute(p, r.program));
    if (!trim(r.args).empty()) cmd += " " + trim(r.args);
    if (o.time_limit > 0) cmd = "timeout -s INT " + std::to_string(o.time_limit) + " " + cmd;
    return cmd;
}

std::string perf_script_command(const ProfileRun& r)
{
    return "perf script -i " + shell_quote(r.perf_data().string()) + " > " + shell_quote(r.script().string());
}

std::string perf_report_command(const ProfileRun& r)
{
    return "perf report -i " + shell_quote(r.perf_data().string());
}

std::string perf_stat_command(const Project& p, const std::string& program, const std::string& args)
{
    std::string cmd = "perf stat -d -- " + shell_quote(absolute(p, program));
    return trim(args).empty() ? cmd : cmd + " " + trim(args);
}

std::string callgrind_command(const Project& p, const ProfileRun& r)
{
    std::string cmd = "valgrind --tool=callgrind --callgrind-out-file=" +
                      shell_quote((r.dir / "callgrind.out").string()) + " " + shell_quote(absolute(p, r.program));
    return trim(r.args).empty() ? cmd : cmd + " " + trim(r.args);
}

std::string render_run(ProfileRun& r)
{
    std::ifstream in(r.script());
    if (!in) return "cannot read " + r.script().string();
    Folded f = fold_perf_script(in);
    r.samples = total_samples(f);
    if (r.samples == 0) return "the recording has no samples (did the program run long enough?)";
    if (!write_file(r.folded(), folded_to_text(f))) return "cannot write " + r.folded().string();
    SvgOptions o;
    o.title = "Flame graph: " + fs::path(r.program).filename().string();
    o.subtitle = r.id + (r.args.empty() ? "" : "  args: " + r.args) +
                 (r.commit.empty() ? "" : "  commit " + r.commit + (r.dirty ? " (modified)" : "")) + "  " +
                 std::to_string(r.samples) + " samples";
    if (!write_file(r.flame(), render_svg(f, o))) return "cannot write " + r.flame().string();
    save_run(r);
    return {};
}

std::string render_comparison(const ProfileRun& before, const ProfileRun& after, const fs::path& out)
{
    auto a = read_file(before.folded()), b = read_file(after.folded());
    if (!a || !b) return "both recordings need their flame graph first";
    SvgOptions o;
    o.title = "Differential flame graph: " + before.id + " -> " + after.id;
    o.subtitle = "width: samples of " + after.id + "; red: larger share than in " + before.id + ", blue: smaller";
    if (!write_file(out, render_diff_svg(parse_folded(*a), parse_folded(*b), o))) return "cannot write " + out.string();
    return {};
}

int perf_event_paranoid()
{
    auto text = read_file("/proc/sys/kernel/perf_event_paranoid");
    if (!text) return -100;
    return to_int(trim(*text), -100);
}

std::string perf_permission_problem(int paranoid)
{
    if (paranoid <= 2) return {};
    return "perf is not allowed to record: kernel.perf_event_paranoid is " + std::to_string(paranoid) +
           " (Debian's default).\n"
           "Allow recording your own programs until the next reboot with\n"
           "    sudo sysctl kernel.perf_event_paranoid=2\n"
           "(1 also records kernel frames), or permanently:\n"
           "    echo 'kernel.perf_event_paranoid = 2' | sudo tee /etc/sysctl.d/60-perf.conf";
}

std::string perf_install_problem(const std::string& out, int status)
{
    if (status == 0 && out.find("not found for kernel") == std::string::npos) return {};
    if (out.find("not found for kernel") != std::string::npos)
        return "perf is installed but not for the running kernel:\n" + trim(out) +
               "\nInstall the matching package (Debian: linux-perf) or reboot into the installed kernel.";
    return "perf is not installed (Debian: apt install linux-perf, Gentoo: emerge dev-util/perf).";
}

} // namespace pgui
