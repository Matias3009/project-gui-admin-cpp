// run_targets.cpp -- variant program paths and build commands.
#include "core/run_targets.hpp"

#include "core/callgraph.hpp"
#include "core/project.hpp"
#include "core/strings.hpp"

#include <algorithm>

namespace pgui {

namespace fs = std::filesystem;

namespace {

bool is_source(const fs::path& f)
{
    std::string e = f.extension().string();
    return e == ".c" || e == ".cpp" || e == ".cc" || e == ".cxx";
}

// names (without extension) of the sources directly in DIR
std::vector<std::string> program_names(const fs::path& dir)
{
    std::vector<std::string> out;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(dir, ec))
        if (e.is_regular_file() && is_source(e.path())) out.push_back(e.path().stem().string());
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

const char* variant_name(BuildVariant v)
{
    switch (v) {
    case BuildVariant::Debug: return "debug";
    case BuildVariant::Profile: return "profile";
    case BuildVariant::Valgrind: return "valgrind";
    case BuildVariant::Normal: break;
    }
    return "";
}

} // namespace

std::string variant_build_command(const Project& p, BuildVariant v)
{
    switch (v) {
    case BuildVariant::Normal: return "make";
    case BuildVariant::Debug: return "make debug";
    case BuildVariant::Profile: return "make profile";
    case BuildVariant::Valgrind: {
        std::string vars = p.kind == TargetKind::Executable
                               ? "TARGET=" + p.target + "-valgrind"
                               : "BIN_DIR=" + p.bin_dir + "/valgrind LIB_DIR=" + p.lib_dir + "/valgrind";
        return "make --no-print-directory BUILD=" + p.build_dir + "/valgrind " + vars +
               " OPT='-O0 -g' SAN_FLAGS= all";
    }
    }
    return "make";
}

long long newest_source_mtime(const Project& p)
{
    long long newest = 0;
    std::error_code ec;
    for (const std::string& d : {p.src_dir, p.include_dir, p.examples_dir, p.tests_dir}) {
        if (d.empty() || !fs::is_directory(p.root / d, ec)) continue;
        for (const auto& e : fs::recursive_directory_iterator(p.root / d, ec))
            if (e.is_regular_file()) newest = std::max(newest, file_mtime(e.path()));
    }
    return newest;
}

std::vector<RunTarget> run_targets(const Project& p, BuildVariant v)
{
    std::vector<RunTarget> out;
    std::string vname = variant_name(v);
    std::string suffix = vname.empty() ? "" : " (" + vname + " build)";
    std::string build = variant_build_command(p, v);
    if (p.kind == TargetKind::Executable) {
        out.push_back({p.bin_dir + "/" + p.target + (vname.empty() ? "" : "-" + vname), p.target + suffix, build});
    } else if (!p.examples_dir.empty()) {
        std::string dir = p.bin_dir + (vname.empty() ? "" : "/" + vname);
        for (const auto& name : program_names(p.root / p.examples_dir))
            out.push_back({dir + "/" + name, "example: " + name + suffix, build});
    }
    if ((v == BuildVariant::Normal || v == BuildVariant::Debug) && !p.tests_dir.empty()) {
        for (const auto& name : program_names(p.root / p.tests_dir)) {
            std::string prog = p.bin_dir + "/tests/" + name;
            out.push_back({prog, "test: " + name + " (normal build)", "make " + shell_quote(prog)});
        }
    }
    long long newest = newest_source_mtime(p);
    std::error_code ec;
    for (auto& t : out) {
        t.exists = fs::exists(p.root / t.program, ec);
        t.stale = t.exists && file_mtime(p.root / t.program) < newest;
    }
    return out;
}

} // namespace pgui
