// callgraph.hpp -- the function call graph of a project and its cache.
//
// A CallGraph has one node per function (identified by its clang USR, so the
// same function seen from several translation units is one node) and one
// edge per caller -> callee pair. The extractor (callgraph_extract.hpp)
// produces one UnitRecord per source file; the records are kept in
// CallGraphCache (.pgui/analysis/callgraph.json) so that only changed files
// are parsed again, and build() merges them into the graph.
#pragma once

#include <cstddef>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace pgui {

// One function.
struct FunctionNode {
    // unique id: the clang USR ("c:@F@main"), or "name@file" from the
    // built-in scanner
    std::string usr;
    // short name ("greet")
    std::string name;
    // with namespaces and classes ("hello::Greeter::greet")
    std::string qualified;
    // name with parameter types ("greet(const std::string &)"), may be empty
    std::string signature;
    // absolute path of the definition (or of a declaration when !defined)
    std::string file;
    int line = 0;
    // defined in the project's own code (not system, vendored or build files)
    bool project = false;
    // a definition was seen (false: only declared, e.g. a libc function)
    bool defined = false;
    // USRs of the virtual methods this method overrides
    std::vector<std::string> overrides;
};

// A call from nodes[from] to nodes[to].
struct CallEdge {
    std::size_t from = 0, to = 0;
    // number of call sites
    int sites = 1;
    // the function is only referenced (address taken, callback) or reached
    // through a virtual call, not called directly
    bool indirect = false;
};

// Which neighbours of a function to show.
enum class CallDirection { Callers, Callees, Both };

// Functions and calls.
struct CallGraph {
    std::vector<FunctionNode> nodes;
    std::vector<CallEdge> edges;
    // for a graph made by subgraph()/project_only(): the index of each node
    // in the graph it was taken from (empty otherwise)
    std::vector<std::size_t> origin;
    // true when the calls come from the approximate scanner
    bool approximate = false;

    // (const std::string& usr) the node with USR
    std::optional<std::size_t> find(const std::string& usr) const;

    // (const std::string& text)
    // nodes whose name or qualified name equals TEXT, project code first
    std::vector<std::size_t> find_by_name(const std::string& text) const;

    // (std::size_t focus, int depth, CallDirection dir, bool project_only)
    // FOCUS and the functions reachable from it in DIR within DEPTH calls;
    // with PROJECT_ONLY, functions outside the project are left out (and not
    // walked through)
    CallGraph subgraph(std::size_t focus, int depth, CallDirection dir, bool project_only) const;

    // the project's functions and the calls between them
    CallGraph project_only() const;

    // project functions that nothing calls or references (main and
    // destructors, which are called implicitly, excluded)
    std::vector<std::size_t> unreachable() const;

    // number of nodes with project == true
    std::size_t project_count() const;

    // (const std::filesystem::path& root)
    // Graphviz text; files are shown relative to ROOT
    std::string to_dot(const std::filesystem::path& root = {}) const;

    // indices of the edges leaving / entering each node (built on demand)
    std::vector<std::vector<std::size_t>> out_edges() const;
    std::vector<std::vector<std::size_t>> in_edges() const;
};

// A call recorded while parsing one file, by USR.
struct UnitCall {
    std::string from, to;
    int sites = 1;
    bool indirect = false;
};

// What one source file contributed, plus what is needed to know whether it
// must be parsed again.
struct UnitRecord {
    // absolute path of the source file
    std::string file;
    // hash of the compiler arguments and the backend
    std::string args_hash;
    // the file and the project headers it includes, with their mtimes
    std::vector<std::pair<std::string, long long>> deps;
    // errors reported by the parser (missing headers...) and the first one
    int errors = 0;
    std::string first_error;
    // functions defined in this file (or its headers) and the functions they call
    std::vector<FunctionNode> functions;
    std::vector<UnitCall> calls;
};

// (const std::filesystem::path& file)
// modification time of FILE in microseconds (exact in a JSON number), 0 when missing
long long file_mtime(const std::filesystem::path& file);

// (const std::string& text) FNV-1a hash of TEXT as 16 hex digits
std::string stable_hash(const std::string& text);

// The records of every analysed file.
struct CallGraphCache {
    // "clang" or "builtin"; a cache from another backend is not reused
    std::string backend;
    // source file -> record
    std::map<std::string, UnitRecord> units;

    // (const std::filesystem::path& file) reads a cache written by save()
    static std::optional<CallGraphCache> load(const std::filesystem::path& file);

    // (const std::filesystem::path& file) writes the cache; false on error
    bool save(const std::filesystem::path& file) const;

    // (const UnitRecord& r, const std::string& args_hash)
    // true when R was made with ARGS_HASH and none of its deps changed
    static bool is_fresh(const UnitRecord& r, const std::string& args_hash);

    // number of files whose source or project headers changed since they
    // were analysed
    std::size_t stale_count() const;

    // merges the records into one graph: nodes by USR (a definition wins
    // over a declaration), the calls of a function taken from the first
    // record that defines it, and calls to a virtual method also linked
    // (indirect) to every override
    CallGraph build() const;
};

// (const std::filesystem::path& root) ROOT/.pgui/analysis/callgraph.json
std::filesystem::path callgraph_cache_path(const std::filesystem::path& root);

} // namespace pgui
