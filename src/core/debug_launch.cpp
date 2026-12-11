// debug_launch.cpp -- debugger command lines and breakpoints.
#include "core/debug_launch.hpp"

#include "core/ini.hpp"
#include "core/project.hpp"
#include "core/strings.hpp"

namespace pgui {

namespace fs = std::filesystem;

DebugOptions debug_options(const Project& p)
{
    DebugOptions o;
    o.debugger = p.extra("debug", "debugger", "gdb") == "lldb" ? "lldb" : "gdb";
    o.args = p.extra("debug", "run_args", p.run_args);
    o.cwd = p.extra("debug", "cwd", "");
    o.env = p.extra("debug", "env", "");
    o.extra = p.extra("debug", "args", "");
    return o;
}

void set_debug_options(Project& p, const DebugOptions& o)
{
    p.set_extra("debug", "debugger", o.debugger);
    p.set_extra("debug", "run_args", o.args);
    p.set_extra("debug", "cwd", o.cwd);
    p.set_extra("debug", "env", o.env);
    p.set_extra("debug", "args", o.extra);
}

fs::path breakpoints_path(const fs::path& root) { return root / ".pgui" / "debug" / "breakpoints.gdb"; }

std::vector<Breakpoint> load_breakpoints(const fs::path& root)
{
    std::vector<Breakpoint> out;
    auto text = read_file(breakpoints_path(root));
    if (!text) return out;
    for (const auto& raw : split(*text, '\n')) {
        std::string line = trim(raw);
        bool enabled = true;
        if (starts_with(line, "#")) {
            // a disabled breakpoint is written "# break LOCATION"
            line = trim(line.substr(1));
            if (!starts_with(line, "break ")) continue;
            enabled = false;
        }
        if (!starts_with(line, "break ")) continue;
        std::string loc = trim(line.substr(6));
        if (!loc.empty()) out.push_back({loc, enabled});
    }
    return out;
}

std::string breakpoints_to_gdb(const std::vector<Breakpoint>& bps)
{
    std::string out = "# breakpoints of this project, kept by project-gui (Tools > Debugger).\n"
                      "# Plain gdb commands: gdb -x .pgui/debug/breakpoints.gdb ...\n"
                      "# A line \"# break LOCATION\" is a disabled breakpoint.\n"
                      "set breakpoint pending on\n";
    for (const auto& b : bps) out += (b.enabled ? "break " : "# break ") + b.location + "\n";
    return out;
}

std::string breakpoints_to_lldb(const std::vector<Breakpoint>& bps)
{
    std::string out = "# generated from breakpoints.gdb by project-gui\n";
    for (const auto& b : bps) {
        if (!b.enabled) continue;
        auto colon = b.location.rfind(':');
        bool file_line = colon != std::string::npos && colon + 1 < b.location.size() &&
                         b.location.find_first_not_of("0123456789", colon + 1) == std::string::npos &&
                         (colon == 0 || b.location[colon - 1] != ':');
        if (file_line)
            out += "breakpoint set --file " + b.location.substr(0, colon) + " --line " + b.location.substr(colon + 1) + "\n";
        else
            out += "breakpoint set --name " + b.location + "\n";
    }
    return out;
}

bool save_breakpoints(const fs::path& root, const std::vector<Breakpoint>& bps)
{
    std::error_code ec;
    fs::create_directories(breakpoints_path(root).parent_path(), ec);
    bool ok = write_file(breakpoints_path(root), breakpoints_to_gdb(bps));
    fs::path lldb = breakpoints_path(root);
    lldb.replace_extension(".lldb");
    return write_file(lldb, breakpoints_to_lldb(bps)) && ok;
}

namespace {

std::string absolute(const Project& p, const std::string& rel)
{
    if (rel.empty()) return p.root.string();
    fs::path f(rel);
    return (f.is_absolute() ? f : p.root / f).lexically_normal().string();
}

// -x options for the files of .pgui/debug that exist
std::string init_files(const Project& p, const std::string& debugger)
{
    std::string out;
    std::error_code ec;
    fs::path dir = p.root / ".pgui" / "debug";
    if (debugger == "lldb") {
        for (const char* f : {"lldbinit", "breakpoints.lldb"})
            if (fs::exists(dir / f, ec)) out += " -s " + shell_quote((dir / f).string());
    } else {
        for (const char* f : {"gdbinit", "breakpoints.gdb"})
            if (fs::exists(dir / f, ec)) out += " -x " + shell_quote((dir / f).string());
    }
    return out;
}

std::string env_prefix(const DebugOptions& o)
{
    auto words = split_words(o.env);
    if (words.empty()) return "";
    std::string out = "env";
    for (const auto& w : words) out += " " + shell_quote(w);
    return out + " ";
}

std::string cd_prefix(const Project& p, const DebugOptions& o)
{
    return "cd " + shell_quote(absolute(p, o.cwd)) + " && ";
}

std::string gdb_base(const Project& p, const DebugOptions& o, bool mi)
{
    std::string cmd = "gdb -q";
    if (mi) cmd += " -i=mi";
    cmd += init_files(p, "gdb");
    // environment and directory are set inside gdb, so that the same command
    // works in a terminal and in Emacs
    cmd += " -ex " + shell_quote("set cwd " + absolute(p, o.cwd));
    for (const auto& w : split_words(o.env)) cmd += " -ex " + shell_quote("set environment " + w);
    if (!trim(o.extra).empty()) cmd += " " + trim(o.extra);
    return cmd;
}

} // namespace

std::string debugger_command(const Project& p, const std::string& program, const DebugOptions& o, bool mi)
{
    std::string args = trim(o.args);
    std::string prog = shell_quote(absolute(p, program));
    if (o.debugger == "lldb") {
        std::string cmd = cd_prefix(p, o) + env_prefix(o) + "lldb" + init_files(p, "lldb");
        if (!trim(o.extra).empty()) cmd += " " + trim(o.extra);
        return cmd + " -- " + prog + (args.empty() ? "" : " " + args);
    }
    return gdb_base(p, o, mi) + " --args " + prog + (args.empty() ? "" : " " + args);
}

std::string attach_command(const Project& p, int pid, const std::string& program, const DebugOptions& o, bool mi)
{
    if (o.debugger == "lldb") return "lldb" + init_files(p, "lldb") + " -p " + std::to_string(pid);
    std::string cmd = gdb_base(p, o, mi) + " -p " + std::to_string(pid);
    if (!program.empty()) cmd += " " + shell_quote(absolute(p, program));
    return cmd;
}

std::string core_command(const Project& p, const std::string& program, const std::string& core,
                         const DebugOptions& o, bool mi)
{
    if (o.debugger == "lldb")
        return "lldb" + init_files(p, "lldb") + " " + shell_quote(absolute(p, program)) + " -c " + shell_quote(core);
    std::string cmd = "gdb -q";
    if (mi) cmd += " -i=mi";
    fs::path init = p.root / ".pgui" / "debug" / "gdbinit";
    std::error_code ec;
    if (fs::exists(init, ec)) cmd += " -x " + shell_quote(init.string());
    return cmd + " " + shell_quote(absolute(p, program)) + " " + shell_quote(core);
}

std::string valgrind_command(const Project& p, const std::string& program, const DebugOptions& o)
{
    std::string args = trim(o.args);
    return cd_prefix(p, o) + env_prefix(o) +
           "valgrind --leak-check=full --show-leak-kinds=definite,indirect --track-origins=yes " +
           shell_quote(absolute(p, program)) + (args.empty() ? "" : " " + args);
}

std::string elisp_string(const std::string& s)
{
    std::string out = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + "\"";
}

std::string emacs_gdb_command(const fs::path& dir, const std::string& gdb_command)
{
    std::string d = dir.string();
    if (d.empty() || d.back() != '/') d += '/';
    std::string expr = "(let ((default-directory " + elisp_string(d) + ")) (gdb " + elisp_string(gdb_command) + "))";
    std::string q = shell_quote(expr);
    return "emacsclient -n --eval " + q + " >/dev/null 2>&1 || exec emacs --eval " + q;
}

int ptrace_scope()
{
    auto text = read_file("/proc/sys/kernel/yama/ptrace_scope");
    if (!text) return -1;
    try {
        return std::stoi(trim(*text));
    } catch (...) {
        return -1;
    }
}

std::string ptrace_problem(int scope)
{
    switch (scope) {
    case 1:
        return "kernel.yama.ptrace_scope is 1: a debugger may only attach to its own child processes.\n"
               "To attach to a program started elsewhere, allow it until the next reboot with\n"
               "    sudo sysctl kernel.yama.ptrace_scope=0\n"
               "or start the program from the debugger instead (Debug button).";
    case 2: return "kernel.yama.ptrace_scope is 2: only root may attach. Run the debugger as root, or set it to 0 with sudo sysctl.";
    case 3: return "kernel.yama.ptrace_scope is 3: attaching is disabled until the next reboot.";
    default: return {};
    }
}

} // namespace pgui
