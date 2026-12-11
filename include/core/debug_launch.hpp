// debug_launch.hpp -- command lines for gdb/lldb, attach, core dumps,
// valgrind, and the project's breakpoint list.
//
// project-gui does not embed a debugger: it builds the command that starts
// the real one, in a terminal (Settings::terminal_command()) or inside Emacs
// (M-x gdb, emacs_gdb_command()). Breakpoints are kept in
// .pgui/debug/breakpoints.gdb as plain gdb commands, so they also work when
// gdb is started by hand (gdb -x .pgui/debug/breakpoints.gdb ...).
#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace pgui {

struct Project;
struct RunTarget;

// How to start the debugger ([debug] in project.pgui).
struct DebugOptions {
    // "gdb" or "lldb"
    std::string debugger = "gdb";
    // program arguments (shell syntax)
    std::string args;
    // working directory, relative to the root ("" = the root)
    std::string cwd;
    // environment for the program: NAME=value words
    std::string env;
    // extra debugger arguments
    std::string extra;
};

// (const Project& p) DebugOptions from P's [debug] section (args default to [build] run_args)
DebugOptions debug_options(const Project& p);

// (Project& p, const DebugOptions& o) stores O in P's [debug] section
void set_debug_options(Project& p, const DebugOptions& o);

// One breakpoint: a gdb location ("src/main.cpp:42", "Greeter::greet").
struct Breakpoint {
    std::string location;
    bool enabled = true;
};

// (const std::filesystem::path& root) ROOT/.pgui/debug/breakpoints.gdb
std::filesystem::path breakpoints_path(const std::filesystem::path& root);

// (const std::filesystem::path& root) the breakpoints of the project
std::vector<Breakpoint> load_breakpoints(const std::filesystem::path& root);

// (const std::filesystem::path& root, const std::vector<Breakpoint>& bps)
// writes breakpoints.gdb (disabled ones as comments) and breakpoints.lldb
bool save_breakpoints(const std::filesystem::path& root, const std::vector<Breakpoint>& bps);

// (const std::vector<Breakpoint>& bps) BPS as gdb commands
std::string breakpoints_to_gdb(const std::vector<Breakpoint>& bps);

// (const std::vector<Breakpoint>& bps) the enabled BPS as lldb commands
std::string breakpoints_to_lldb(const std::vector<Breakpoint>& bps);

// (const Project& p, const std::string& program, const DebugOptions& o, bool mi)
// the shell command that starts the debugger on PROGRAM (relative to the
// root) with the project's init file, breakpoints, environment, working
// directory and arguments. MI: gdb's machine interface (for Emacs)
std::string debugger_command(const Project& p, const std::string& program, const DebugOptions& o, bool mi = false);

// (const Project& p, int pid, const std::string& program, const DebugOptions& o, bool mi)
// attaches the debugger to process PID
std::string attach_command(const Project& p, int pid, const std::string& program, const DebugOptions& o,
                           bool mi = false);

// (const Project& p, const std::string& program, const std::string& core, const DebugOptions& o, bool mi)
// opens the core file CORE of PROGRAM
std::string core_command(const Project& p, const std::string& program, const std::string& core,
                         const DebugOptions& o, bool mi = false);

// (const Project& p, const std::string& program, const DebugOptions& o)
// runs PROGRAM under valgrind memcheck
std::string valgrind_command(const Project& p, const std::string& program, const DebugOptions& o);

// (const std::string& s) S as an Emacs Lisp string literal
std::string elisp_string(const std::string& s);

// (const std::filesystem::path& dir, const std::string& gdb_command)
// a shell command that runs GDB_COMMAND (started with -i=mi) in Emacs'
// M-x gdb with DIR as the default directory: in the running Emacs through
// emacsclient, or in a new Emacs when no server runs
std::string emacs_gdb_command(const std::filesystem::path& dir, const std::string& gdb_command);

// value of /proc/sys/kernel/yama/ptrace_scope, -1 when absent
int ptrace_scope();

// (int scope) why attaching may fail with this ptrace_scope, "" when it should work
std::string ptrace_problem(int scope);

} // namespace pgui
