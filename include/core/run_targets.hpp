// run_targets.hpp -- the programs a project builds, per build variant.
//
// The generated rules build each variant into its own place (see
// generate_rules_mk()): executables get a suffix (bin/<target>-debug),
// library projects a subdirectory (bin/debug/<example>). The debugger and
// the profiler use this to offer "what to run" and to build it first.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace pgui {

struct Project;

// Which build of the project.
enum class BuildVariant {
    // `make`: the normal build
    Normal,
    // `make debug`: -O0 -g3 + sanitizers
    Debug,
    // `make profile`: -O2 -g + frame pointers
    Profile,
    // -O0 -g without sanitizers, for valgrind (which does not mix with ASan)
    Valgrind,
};

// A program that can be run, debugged or profiled.
struct RunTarget {
    // path relative to the project root ("bin/hello-debug")
    std::string program;
    // shown in the GUI ("hello (debug build)", "test: test_parser")
    std::string label;
    // shell command (run in the root) that builds it
    std::string build;
    // the file exists / is older than the newest source
    bool exists = false, stale = false;
};

// (const Project& p, BuildVariant v)
// the command that builds variant V of the whole project
std::string variant_build_command(const Project& p, BuildVariant v);

// (const Project& p, BuildVariant v)
// the programs of variant V: the executable, or every example of a library
// project; for Normal and Debug also the test programs (tests are always a
// normal build)
std::vector<RunTarget> run_targets(const Project& p, BuildVariant v);

// (const Project& p)
// the newest modification time (microseconds, see file_mtime()) of the
// project's sources and headers
long long newest_source_mtime(const Project& p);

} // namespace pgui
