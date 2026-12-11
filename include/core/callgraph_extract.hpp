// callgraph_extract.hpp -- finds the functions of a project and their calls.
//
// Two backends fill the same UnitRecords (callgraph.hpp):
//   clang    libclang parses every source file with its real compiler flags
//            (from compile_commands.json when it exists, otherwise asked from
//            the project's own Makefile with `make --eval`). Exact: macros,
//            overloads, templates, methods and virtual calls are resolved.
//   builtin  a token scanner that needs nothing installed. Approximate: it
//            matches calls by name, so overloads and same-named functions
//            are merged and calls through macros are missed.
// The clang backend exists when project-gui was built with libclang
// (libclang_available()); otherwise "clang" falls back to "builtin".
#pragma once

#include "core/callgraph.hpp"

#include <atomic>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace pgui {

struct Project;
class LibraryCatalog;

// One file to parse.
struct SourceUnit {
    // absolute path
    std::string file;
    // compiler arguments without the compiler, -c, -o and the file itself;
    // include paths made absolute
    std::vector<std::string> args;
    // C++ (true) or C
    bool cxx = true;
};

// The files to parse and where their flags came from.
struct UnitList {
    std::vector<SourceUnit> units;
    // "compile_commands.json", "Makefile" or "project settings"
    std::string flags_from;
    std::vector<std::string> warnings;
};

// Decides which files are the project's own code.
struct ProjectFilter {
    std::filesystem::path root;
    // absolute directories that are never project code (build, bin,
    // vendored libraries, [analysis] exclude)
    std::vector<std::filesystem::path> excluded;

    // (const std::string& file) true when FILE is under root and not excluded
    bool is_project(const std::string& file) const;
};

// (const Project& p, const LibraryCatalog& catalog, const std::vector<std::string>& exclude)
// the filter of P: build/bin/lib dirs, vendored library dirs and EXCLUDE
// (directories relative to the root) are not project code
ProjectFilter make_project_filter(const Project& p, const LibraryCatalog& catalog,
                                  const std::vector<std::string>& exclude);

// (const Project& p, const ProjectFilter& filter, bool use_compdb)
// the project's source files with their flags; uses compile_commands.json
// when present (and USE_COMPDB), else `make --eval` on the project's
// Makefile, else flags derived from project.pgui
UnitList collect_units(const Project& p, const ProjectFilter& filter, bool use_compdb = true);

// (const Project& p, const ProjectFilter& filter)
// the project's own source files (recursive in src, top level of examples
// and tests), absolute and sorted
std::vector<std::string> project_source_files(const Project& p, const ProjectFilter& filter);

// (const std::string& command)
// splits a shell command line into words (quotes and backslashes handled)
std::vector<std::string> split_command_line(const std::string& command);

// true when project-gui was built with libclang
bool libclang_available();

// (const SourceUnit& unit, const ProjectFilter& filter)
// parses UNIT with libclang; the record is empty (errors = 1) without libclang
UnitRecord extract_with_clang(const SourceUnit& unit, const ProjectFilter& filter);

// (const SourceUnit& unit, const ProjectFilter& filter)
// scans UNIT with the built-in approximate scanner
UnitRecord extract_builtin(const SourceUnit& unit, const ProjectFilter& filter);

// (const std::string& text) TEXT without comments, strings and preprocessor
// lines (same length; removed characters become spaces, newlines kept)
std::string strip_c_source(const std::string& text);

// Progress of analyze_project(), reported after every file.
struct AnalysisProgress {
    std::size_t done = 0, total = 0;
    std::string file;
};

// What analyze_project() did.
struct AnalysisResult {
    CallGraph graph;
    // "clang" or "builtin"
    std::string backend;
    // where the flags came from (UnitList::flags_from)
    std::string flags_from;
    // files parsed now / taken from the cache
    std::size_t parsed = 0, reused = 0;
    // files whose parse reported errors, with the first message of each
    std::vector<std::string> problems;
    std::vector<std::string> warnings;
    bool cancelled = false;
};

// Settings of the analysis ([analysis] in project.pgui).
struct AnalysisOptions {
    // "clang" or "builtin"
    std::string backend = "clang";
    // directories (relative to the root) never analysed
    std::vector<std::string> exclude;
    // parser threads (0 = one per core, at most 8)
    unsigned threads = 0;
    // ignore the cache and parse everything
    bool force = false;
};

// (const Project& p, const LibraryCatalog& catalog, const AnalysisOptions& opts,
//  const std::function<void(const AnalysisProgress&)>& progress,
//  const std::atomic<bool>* cancel)
// analyses the project: reuses the fresh records of the cache, parses the
// other files (in parallel), saves the cache and returns the merged graph.
// PROGRESS is called from the worker threads (it must be thread-safe);
// setting *CANCEL stops after the files being parsed
AnalysisResult analyze_project(const Project& p, const LibraryCatalog& catalog, const AnalysisOptions& opts,
                               const std::function<void(const AnalysisProgress&)>& progress = {},
                               const std::atomic<bool>* cancel = nullptr);

// (const Project& p) AnalysisOptions from P's [analysis] section
AnalysisOptions analysis_options(const Project& p);

} // namespace pgui
