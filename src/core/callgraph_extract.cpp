// callgraph_extract.cpp -- source discovery, the libclang backend, the
// built-in scanner and the incremental, parallel analysis driver.
#include "core/callgraph_extract.hpp"

#include "core/ini.hpp"
#include "core/json.hpp"
#include "core/library_catalog.hpp"
#include "core/process.hpp"
#include "core/project.hpp"
#include "core/strings.hpp"

#include <algorithm>
#include <cctype>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <unordered_map>
#include <unordered_set>

#ifndef PGUI_HAVE_LIBCLANG
#define PGUI_HAVE_LIBCLANG 0
#endif

#if PGUI_HAVE_LIBCLANG
#include <clang-c/Index.h>
#endif

namespace pgui {

namespace fs = std::filesystem;

// ---- which files are the project's ------------------------------------------

namespace {

bool is_under(const fs::path& file, const fs::path& dir)
{
    fs::path rel = file.lexically_relative(dir);
    return !rel.empty() && *rel.begin() != "..";
}

bool is_source_ext(const std::string& ext)
{
    return ext == ".c" || ext == ".cpp" || ext == ".cc" || ext == ".cxx";
}

bool is_header_ext(const std::string& ext)
{
    return ext == ".h" || ext == ".hpp" || ext == ".hh" || ext == ".hxx" || ext == ".inl";
}

} // namespace

bool ProjectFilter::is_project(const std::string& file) const
{
    if (file.empty()) return false;
    fs::path f = fs::path(file).lexically_normal();
    if (!is_under(f, root)) return false;
    for (const auto& ex : excluded)
        if (is_under(f, ex)) return false;
    return true;
}

ProjectFilter make_project_filter(const Project& p, const LibraryCatalog& catalog,
                                  const std::vector<std::string>& exclude)
{
    ProjectFilter f;
    f.root = p.root.lexically_normal();
    auto add = [&](const std::string& rel) {
        if (rel.empty() || rel == ".") return;
        f.excluded.push_back((f.root / rel).lexically_normal());
    };
    for (const auto& d : {p.build_dir, p.bin_dir, p.lib_dir, std::string(".pgui"), std::string(".git")}) add(d);
    LibraryCatalog cat = catalog.with_project(p);
    for (const auto& id : cat.resolve(p.libraries))
        if (const Library* lib = cat.find(id); lib && lib->kind == LibraryKind::Vendored) add(lib->dir);
    for (const auto& d : exclude) add(d);
    return f;
}

// ---- command lines -----------------------------------------------------------

std::vector<std::string> split_command_line(const std::string& command)
{
    std::vector<std::string> out;
    std::string cur;
    bool in_word = false;
    char quote = 0;
    for (std::size_t i = 0; i < command.size(); ++i) {
        char c = command[i];
        if (quote) {
            if (c == quote) {
                quote = 0;
            } else if (c == '\\' && quote == '"' && i + 1 < command.size() &&
                       (command[i + 1] == '"' || command[i + 1] == '\\' || command[i + 1] == '$')) {
                cur += command[++i];
            } else {
                cur += c;
            }
        } else if (c == '\'' || c == '"') {
            quote = c;
            in_word = true;
        } else if (c == '\\' && i + 1 < command.size()) {
            cur += command[++i];
            in_word = true;
        } else if (c == ' ' || c == '\t' || c == '\n') {
            if (in_word) out.push_back(cur);
            cur.clear();
            in_word = false;
        } else {
            cur += c;
            in_word = true;
        }
    }
    if (in_word) out.push_back(cur);
    return out;
}

namespace {

// ARGS (without the compiler) cleaned for parsing: output and dependency
// options dropped, include paths made absolute against BASE, FILE removed
std::vector<std::string> clean_args(const std::vector<std::string>& args, const fs::path& base,
                                    const std::string& file)
{
    static const std::set<std::string> drop = {"-c", "-MMD", "-MD", "-MP", "-M", "-MM", "-pipe"};
    static const std::set<std::string> drop_with_value = {"-o", "-MF", "-MT", "-MQ"};
    static const std::vector<std::string> path_opts = {"-I", "-isystem", "-iquote", "-idirafter", "-include"};
    auto absolute = [&](const std::string& p) {
        if (p.empty() || fs::path(p).is_absolute()) return p;
        return (base / p).lexically_normal().string();
    };
    std::vector<std::string> out;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        if (drop.count(a)) continue;
        if (drop_with_value.count(a)) {
            ++i;
            continue;
        }
        if (starts_with(a, "-o") && a.size() > 2) continue;
        if (!file.empty() && (a == file || absolute(a) == file)) continue;
        bool handled = false;
        for (const auto& opt : path_opts) {
            if (a == opt && i + 1 < args.size()) {
                out.push_back(a);
                out.push_back(absolute(args[++i]));
                handled = true;
                break;
            }
            if (opt == "-I" && starts_with(a, "-I") && a.size() > 2) {
                out.push_back("-I" + absolute(a.substr(2)));
                handled = true;
                break;
            }
        }
        if (!handled) out.push_back(a);
    }
    return out;
}

bool is_cxx_file(const std::string& file)
{
    std::string ext = fs::path(file).extension().string();
    return ext != ".c";
}

void add_tree(const fs::path& dir, bool recursive, const ProjectFilter& filter, std::vector<std::string>& out,
              bool headers)
{
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return;
    auto take = [&](const fs::directory_entry& e) {
        if (!e.is_regular_file()) return;
        std::string ext = e.path().extension().string();
        if (!(headers ? is_header_ext(ext) : is_source_ext(ext))) return;
        std::string f = e.path().lexically_normal().string();
        if (filter.is_project(f) && std::find(out.begin(), out.end(), f) == out.end()) out.push_back(f);
    };
    if (recursive) {
        for (const auto& e : fs::recursive_directory_iterator(dir, fs::directory_options::skip_permission_denied, ec))
            take(e);
    } else {
        for (const auto& e : fs::directory_iterator(dir, ec)) take(e);
    }
}

// the project's files: sources (recursive in src, top level of examples and tests)
std::vector<std::string> project_files(const Project& p, const ProjectFilter& filter, bool headers)
{
    std::vector<std::string> files;
    add_tree(p.root / p.src_dir, true, filter, files, headers);
    if (headers && !p.include_dir.empty()) add_tree(p.root / p.include_dir, true, filter, files, true);
    if (!p.examples_dir.empty()) add_tree(p.root / p.examples_dir, false, filter, files, headers);
    if (!p.tests_dir.empty()) add_tree(p.root / p.tests_dir, false, filter, files, headers);
    std::sort(files.begin(), files.end());
    return files;
}

bool units_from_compdb(const fs::path& compdb, const ProjectFilter& filter, UnitList& out)
{
    auto text = read_file(compdb);
    if (!text) return false;
    std::string error;
    auto json = Json::parse(*text, &error);
    if (!json || !json->is_array()) {
        out.warnings.push_back(compdb.filename().string() + " is not valid JSON (" + error +
                               "): run `make compdb` again");
        return false;
    }
    std::set<std::string> seen;
    for (const auto& e : json->items()) {
        fs::path dir = e["directory"].as_string();
        fs::path file = e["file"].as_string();
        if (file.is_relative()) file = dir / file;
        std::string f = file.lexically_normal().string();
        if (!is_source_ext(file.extension().string()) || !filter.is_project(f) || !seen.insert(f).second) continue;
        std::vector<std::string> argv;
        if (e["arguments"].is_array()) {
            for (const auto& a : e["arguments"].items()) argv.push_back(a.as_string());
        } else {
            argv = split_command_line(e["command"].as_string());
        }
        if (!argv.empty()) argv.erase(argv.begin()); // the compiler
        out.units.push_back({f, clean_args(argv, dir, f), is_cxx_file(f)});
    }
    std::sort(out.units.begin(), out.units.end(),
              [](const SourceUnit& a, const SourceUnit& b) { return a.file < b.file; });
    out.flags_from = "compile_commands.json";
    return true;
}

} // namespace

std::vector<std::string> project_source_files(const Project& p, const ProjectFilter& filter)
{
    return project_files(p, filter, false);
}

UnitList collect_units(const Project& p, const ProjectFilter& filter, bool use_compdb)
{
    UnitList out;
    for (const fs::path& compdb : {p.root / "compile_commands.json", p.root / p.build_dir / "compile_commands.json"}) {
        if (!use_compdb) break;
        std::error_code ec;
        if (fs::exists(compdb, ec) && units_from_compdb(compdb, filter, out)) {
            // files added since the last `make compdb` are parsed with the flags
            // of the first known file
            auto files = project_files(p, filter, false);
            std::set<std::string> known;
            for (const auto& u : out.units) known.insert(u.file);
            std::size_t missing = 0;
            for (const auto& f : files) {
                if (known.count(f) || out.units.empty()) continue;
                SourceUnit u = out.units.front();
                u.file = f;
                u.cxx = is_cxx_file(f);
                out.units.push_back(u);
                ++missing;
            }
            if (missing)
                out.warnings.push_back(std::to_string(missing) +
                                       " source file(s) are not in compile_commands.json yet; run "
                                       "`make compdb` to give them their exact flags");
            return out;
        }
    }

    // ask the project's Makefile for the flags (it includes .pgui/config.mk)
    std::vector<std::string> cpp, c, cxx;
    ProcessResult r = run_command(
        "make -s --no-print-directory --eval='__pgui_flags: ; $(info PGUI:$(PGUI_FORMAT))"
        "$(info CPP:$(ALL_CPPFLAGS))$(info C:$(ALL_CFLAGS))$(info CXX:$(ALL_CXXFLAGS))@:' __pgui_flags",
        p.root);
    bool from_make = false;
    if (r.ok()) {
        for (const auto& line : split(r.output, '\n')) {
            if (starts_with(line, "PGUI:") && !trim(line.substr(5)).empty()) from_make = true;
            if (starts_with(line, "CPP:")) cpp = split_command_line(line.substr(4));
            if (starts_with(line, "C:")) c = split_command_line(line.substr(2));
            if (starts_with(line, "CXX:")) cxx = split_command_line(line.substr(4));
        }
    }
    if (from_make) {
        out.flags_from = "Makefile";
    } else {
        out.flags_from = "project settings";
        cpp.clear();
        for (const auto& d : {p.include_dir, p.src_dir})
            if (!d.empty()) cpp.push_back("-I" + d);
        for (const auto& d : p.include_dirs) cpp.push_back("-I" + d);
        for (const auto& d : split_words(p.defines)) cpp.push_back(starts_with(d, "-D") ? d : "-D" + d);
        c = {"-std=" + p.c_std};
        cxx = {"-std=" + p.cxx_std};
        out.warnings.push_back("the Makefile does not include .pgui/config.mk: flags derived from "
                               "project.pgui (run `make compdb` for exact ones)");
    }
    for (const auto& f : project_files(p, filter, false)) {
        bool is_cxx = is_cxx_file(f);
        std::vector<std::string> args = cpp;
        args.insert(args.end(), is_cxx ? cxx.begin() : c.begin(), is_cxx ? cxx.end() : c.end());
        out.units.push_back({f, clean_args(args, p.root, f), is_cxx});
    }
    return out;
}

// ---- libclang ----------------------------------------------------------------

bool libclang_available() { return PGUI_HAVE_LIBCLANG != 0; }

#if PGUI_HAVE_LIBCLANG

namespace {

std::string take(CXString s)
{
    const char* c = clang_getCString(s);
    std::string out = c ? c : "";
    clang_disposeString(s);
    return out;
}

bool is_function_kind(CXCursorKind k)
{
    return k == CXCursor_FunctionDecl || k == CXCursor_CXXMethod || k == CXCursor_Constructor ||
           k == CXCursor_Destructor || k == CXCursor_ConversionFunction || k == CXCursor_FunctionTemplate;
}

std::string file_name(CXFile f)
{
    if (!f) return {};
    std::string real = take(clang_File_tryGetRealPathName(f));
    if (real.empty()) real = take(clang_getFileName(f));
    if (real.empty()) return {};
    return fs::absolute(real).lexically_normal().string();
}

void cursor_location(CXCursor c, std::string& file, int& line)
{
    CXFile f = nullptr;
    unsigned l = 0, col = 0, off = 0;
    clang_getExpansionLocation(clang_getCursorLocation(c), &f, &l, &col, &off);
    file = file_name(f);
    line = static_cast<int>(l);
}

std::string qualified_name(CXCursor c)
{
    std::string q = take(clang_getCursorSpelling(c));
    CXCursor p = clang_getCursorSemanticParent(c);
    for (int guard = 0; guard < 64 && !clang_Cursor_isNull(p); ++guard) {
        CXCursorKind k = clang_getCursorKind(p);
        if (k == CXCursor_TranslationUnit || clang_isInvalid(k)) break;
        if (k == CXCursor_Namespace || k == CXCursor_ClassDecl || k == CXCursor_StructDecl ||
            k == CXCursor_UnionDecl || k == CXCursor_ClassTemplate ||
            k == CXCursor_ClassTemplatePartialSpecialization) {
            std::string s = take(clang_getCursorSpelling(p));
            // anonymous namespaces only add noise; anonymous classes keep a name
            if (s.empty() && k == CXCursor_Namespace) {
                p = clang_getCursorSemanticParent(p);
                continue;
            }
            if (s.empty()) s = "(anonymous)";
            q = s + "::" + q;
        }
        p = clang_getCursorSemanticParent(p);
    }
    return q;
}

// a member of a template specialization -> the template's member
CXCursor generic(CXCursor c)
{
    CXCursor t = clang_getSpecializedCursorTemplate(c);
    return clang_Cursor_isNull(t) ? c : t;
}

struct ClangVisit {
    const ProjectFilter* filter = nullptr;
    UnitRecord* rec = nullptr;
    // usr -> index in rec->functions
    std::unordered_map<std::string, std::size_t> known;
    // usr -> skipped (system code not worth a node)
    std::unordered_set<std::string> ignored;
    std::unordered_map<std::string, bool> project_file;
    // the function whose body is being visited, and what it calls/references
    std::string current;
    std::map<std::string, int> direct;
    std::set<std::string> referenced;

    bool is_project(const std::string& file)
    {
        auto it = project_file.find(file);
        if (it != project_file.end()) return it->second;
        return project_file[file] = filter->is_project(file);
    }

    FunctionNode make_node(CXCursor c, const std::string& usr, bool defined)
    {
        FunctionNode n;
        n.usr = usr;
        n.name = take(clang_getCursorSpelling(c));
        n.qualified = qualified_name(c);
        n.signature = take(clang_getCursorDisplayName(c));
        cursor_location(c, n.file, n.line);
        n.project = is_project(n.file);
        n.defined = defined;
        return n;
    }

    void add(FunctionNode n)
    {
        auto it = known.find(n.usr);
        if (it == known.end()) {
            known[n.usr] = rec->functions.size();
            rec->functions.push_back(std::move(n));
        } else if (n.defined && !rec->functions[it->second].defined) {
            rec->functions[it->second] = std::move(n);
        }
    }

    // the USR of a referenced function, recording a declaration node for it
    // ("" for library internals that would only clutter the graph)
    std::string callee(CXCursor ref)
    {
        ref = generic(ref);
        std::string usr = take(clang_getCursorUSR(ref));
        if (usr.empty() || ignored.count(usr)) return {};
        if (known.count(usr)) return usr;
        FunctionNode n = make_node(ref, usr, false);
        if (!n.project && (starts_with(n.qualified, "std::") || starts_with(n.qualified, "__gnu_cxx::") ||
                           starts_with(n.name, "__") || n.name.empty())) {
            ignored.insert(usr);
            return {};
        }
        add(std::move(n));
        return usr;
    }

    void flush()
    {
        for (const auto& [usr, n] : direct) rec->calls.push_back({current, usr, n, false});
        for (const auto& usr : referenced)
            if (!direct.count(usr)) rec->calls.push_back({current, usr, 1, true});
    }
};

CXChildVisitResult visit(CXCursor c, CXCursor /*parent*/, CXClientData data)
{
    auto& v = *static_cast<ClangVisit*>(data);
    CXCursorKind k = clang_getCursorKind(c);
    if (v.current.empty() && clang_Location_isInSystemHeader(clang_getCursorLocation(c)))
        return CXChildVisit_Continue;

    if (is_function_kind(k) && clang_isCursorDefinition(c)) {
        std::string usr = take(clang_getCursorUSR(c));
        if (usr.empty()) return CXChildVisit_Continue;
        FunctionNode n = v.make_node(c, usr, true);
        // bodies outside the project (vendored headers) are not walked
        if (!n.project) return v.current.empty() ? CXChildVisit_Continue : CXChildVisit_Recurse;
        if (k == CXCursor_CXXMethod) {
            CXCursor* overridden = nullptr;
            unsigned count = 0;
            clang_getOverriddenCursors(c, &overridden, &count);
            for (unsigned i = 0; i < count; ++i) {
                std::string o = v.callee(overridden[i]);
                if (!o.empty()) n.overrides.push_back(o);
            }
            if (overridden) clang_disposeOverriddenCursors(overridden);
        }
        v.add(std::move(n));
        std::string saved = std::move(v.current);
        auto saved_direct = std::move(v.direct);
        auto saved_ref = std::move(v.referenced);
        v.current = usr;
        v.direct.clear();
        v.referenced.clear();
        clang_visitChildren(c, visit, data);
        v.flush();
        v.current = std::move(saved);
        v.direct = std::move(saved_direct);
        v.referenced = std::move(saved_ref);
        return CXChildVisit_Continue;
    }

    if (!v.current.empty()) {
        if (k == CXCursor_CallExpr) {
            CXCursor ref = clang_getCursorReferenced(c);
            if (!clang_Cursor_isNull(ref) && is_function_kind(clang_getCursorKind(ref)))
                if (std::string u = v.callee(ref); !u.empty()) ++v.direct[u];
        } else if (k == CXCursor_DeclRefExpr || k == CXCursor_MemberRefExpr) {
            CXCursor ref = clang_getCursorReferenced(c);
            if (!clang_Cursor_isNull(ref) && is_function_kind(clang_getCursorKind(ref)))
                if (std::string u = v.callee(ref); !u.empty()) v.referenced.insert(u);
        } else if (k == CXCursor_OverloadedDeclRef) {
            // a dependent call inside a template: every candidate
            unsigned n = clang_getNumOverloadedDecls(c);
            for (unsigned i = 0; i < n; ++i) {
                CXCursor d = clang_getOverloadedDecl(c, i);
                if (!is_function_kind(clang_getCursorKind(d))) continue;
                if (std::string u = v.callee(d); !u.empty()) {
                    if (n == 1) ++v.direct[u];
                    else v.referenced.insert(u);
                }
            }
        }
    }
    return CXChildVisit_Recurse;
}

struct IncludeVisit {
    const ProjectFilter* filter;
    std::set<std::string> files;
};

void collect_include(CXFile f, CXSourceLocation*, unsigned, CXClientData data)
{
    auto& iv = *static_cast<IncludeVisit*>(data);
    std::string name = file_name(f);
    if (iv.filter->is_project(name)) iv.files.insert(name);
}

// clang's resource directory (its stddef.h, stdarg.h...): the one clang
// reported at build time, or $PGUI_CLANG_RESOURCE_DIR; empty lets libclang
// guess from its own location
const std::string& resource_dir()
{
    static const std::string dir = [] {
        std::vector<std::string> candidates{env_or_empty("PGUI_CLANG_RESOURCE_DIR")};
#ifdef PGUI_CLANG_RESOURCE_DIR
        candidates.push_back(PGUI_CLANG_RESOURCE_DIR);
#endif
        std::error_code ec;
        for (const auto& c : candidates)
            if (!c.empty() && fs::exists(fs::path(c) / "include" / "stddef.h", ec)) return c;
        return std::string();
    }();
    return dir;
}

// only the options that change what the code means (for a retry when the
// full command line is refused, e.g. gcc-only options)
std::vector<std::string> essential_args(const std::vector<std::string>& args)
{
    std::vector<std::string> out;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        bool with_value = a == "-I" || a == "-isystem" || a == "-iquote" || a == "-include" || a == "-D" ||
                          a == "-U" || a == "-idirafter";
        if (with_value && i + 1 < args.size()) {
            out.push_back(a);
            out.push_back(args[++i]);
        } else if (starts_with(a, "-I") || starts_with(a, "-D") || starts_with(a, "-U") || starts_with(a, "-std=") ||
                   a == "-pthread" || a == "-fopenmp") {
            out.push_back(a);
        }
    }
    return out;
}

} // namespace

UnitRecord extract_with_clang(const SourceUnit& unit, const ProjectFilter& filter)
{
    UnitRecord rec;
    rec.file = unit.file;
    CXIndex index = clang_createIndex(0, 0);
    CXTranslationUnit tu = nullptr;
    auto parse = [&](const std::vector<std::string>& args) {
        std::vector<const char*> argv;
        argv.push_back(unit.cxx ? "clang++" : "clang");
        if (!resource_dir().empty()) {
            argv.push_back("-resource-dir");
            argv.push_back(resource_dir().c_str());
        }
        for (const auto& a : args) argv.push_back(a.c_str());
        argv.push_back("-w"); // warnings are not our business here
        return clang_parseTranslationUnit2FullArgv(index, unit.file.c_str(), argv.data(),
                                                   static_cast<int>(argv.size()), nullptr, 0,
                                                   CXTranslationUnit_KeepGoing, &tu);
    };
    CXErrorCode err = parse(unit.args);
    if (err != CXError_Success || !tu) err = parse(essential_args(unit.args));
    if (err != CXError_Success || !tu) {
        rec.errors = 1;
        rec.first_error = "libclang could not parse the file (error " + std::to_string(static_cast<int>(err)) + ")";
        rec.deps.emplace_back(unit.file, file_mtime(unit.file));
        clang_disposeIndex(index);
        return rec;
    }

    unsigned ndiag = clang_getNumDiagnostics(tu);
    for (unsigned i = 0; i < ndiag; ++i) {
        CXDiagnostic d = clang_getDiagnostic(tu, i);
        if (clang_getDiagnosticSeverity(d) >= CXDiagnostic_Error) {
            if (rec.errors++ == 0)
                rec.first_error = take(clang_formatDiagnostic(d, CXDiagnostic_DisplaySourceLocation));
        }
        clang_disposeDiagnostic(d);
    }

    ClangVisit v;
    v.filter = &filter;
    v.rec = &rec;
    clang_visitChildren(clang_getTranslationUnitCursor(tu), visit, &v);

    IncludeVisit iv{&filter, {}};
    clang_getInclusions(tu, collect_include, &iv);
    iv.files.insert(unit.file);
    for (const auto& f : iv.files) rec.deps.emplace_back(f, file_mtime(f));

    clang_disposeTranslationUnit(tu);
    clang_disposeIndex(index);
    return rec;
}

#else

UnitRecord extract_with_clang(const SourceUnit& unit, const ProjectFilter&)
{
    UnitRecord rec;
    rec.file = unit.file;
    rec.errors = 1;
    rec.first_error = "project-gui was built without libclang";
    return rec;
}

#endif

// ---- built-in scanner -----------------------------------------------------------

std::string strip_c_source(const std::string& text)
{
    std::string out = text;
    std::size_t n = text.size();
    std::size_t i = 0;
    bool line_start = true;
    auto blank = [&](std::size_t from, std::size_t to) {
        for (std::size_t k = from; k < to && k < n; ++k)
            if (out[k] != '\n') out[k] = ' ';
    };
    while (i < n) {
        char c = text[i];
        if (line_start && (c == ' ' || c == '\t')) {
            ++i;
            continue;
        }
        if (line_start && c == '#') {
            // preprocessor line, with backslash continuations
            std::size_t j = i;
            while (j < n && !(text[j] == '\n' && (j == 0 || text[j - 1] != '\\'))) ++j;
            blank(i, j);
            i = j;
            continue;
        }
        line_start = false;
        if (c == '\n') {
            line_start = true;
            ++i;
        } else if (c == '/' && i + 1 < n && text[i + 1] == '/') {
            std::size_t j = text.find('\n', i);
            if (j == std::string::npos) j = n;
            blank(i, j);
            i = j;
        } else if (c == '/' && i + 1 < n && text[i + 1] == '*') {
            std::size_t j = text.find("*/", i + 2);
            j = j == std::string::npos ? n : j + 2;
            blank(i, j);
            i = j;
        } else if (c == 'R' && i + 1 < n && text[i + 1] == '"' &&
                   (i == 0 || !(std::isalnum(static_cast<unsigned char>(text[i - 1])) || text[i - 1] == '_'))) {
            std::size_t open = text.find('(', i + 2);
            if (open == std::string::npos) {
                ++i;
                continue;
            }
            std::string close = ")" + text.substr(i + 2, open - i - 2) + "\"";
            std::size_t j = text.find(close, open);
            j = j == std::string::npos ? n : j + close.size();
            blank(i + 1, j);
            i = j;
        } else if (c == '"' || c == '\'') {
            std::size_t j = i + 1;
            while (j < n && text[j] != c && text[j] != '\n') j += text[j] == '\\' ? 2 : 1;
            blank(i + 1, std::min(j, n));
            i = j + 1;
        } else {
            ++i;
        }
    }
    return out;
}

namespace {

struct Token {
    std::string text;
    int line;
};

std::vector<Token> tokenize(const std::string& s)
{
    std::vector<Token> out;
    int line = 1;
    std::size_t n = s.size();
    for (std::size_t i = 0; i < n;) {
        char c = s[i];
        if (c == '\n') {
            ++line;
            ++i;
        } else if (std::isspace(static_cast<unsigned char>(c))) {
            ++i;
        } else if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            std::size_t j = i;
            while (j < n && (std::isalnum(static_cast<unsigned char>(s[j])) || s[j] == '_')) ++j;
            out.push_back({s.substr(i, j - i), line});
            i = j;
        } else if (std::isdigit(static_cast<unsigned char>(c))) {
            std::size_t j = i;
            while (j < n && (std::isalnum(static_cast<unsigned char>(s[j])) || s[j] == '.' || s[j] == '\'')) ++j;
            out.push_back({"0", line});
            i = j;
        } else if (i + 1 < n && ((c == ':' && s[i + 1] == ':') || (c == '-' && s[i + 1] == '>'))) {
            out.push_back({s.substr(i, 2), line});
            i += 2;
        } else {
            out.push_back({std::string(1, c), line});
            ++i;
        }
    }
    return out;
}

bool is_ident(const std::string& t)
{
    return !t.empty() && (std::isalpha(static_cast<unsigned char>(t[0])) || t[0] == '_');
}

const std::unordered_set<std::string>& keywords()
{
    static const std::unordered_set<std::string> k = {
        "if", "else", "for", "while", "do", "switch", "case", "return", "sizeof", "alignof", "alignas",
        "decltype", "catch", "throw", "try", "static_assert", "new", "delete", "typeid", "noexcept",
        "static_cast", "dynamic_cast", "const_cast", "reinterpret_cast", "defined", "requires",
        "co_await", "co_return", "co_yield", "operator", "template", "typename", "using", "namespace",
        "class", "struct", "union", "enum", "public", "private", "protected", "virtual", "explicit",
        "__attribute__", "__declspec", "asm", "__asm__", "_Generic", "_Static_assert", "goto", "break",
        "continue", "default", "const", "volatile", "static", "inline", "extern", "constexpr", "consteval",
        "constinit", "auto", "void", "int", "char", "bool", "float", "double", "long", "short", "unsigned",
        "signed", "this", "nullptr", "true", "false",
    };
    return k;
}

// index just past the group opened at TOKS[i] ("(" "[" "{" "<"), or toks.size()
std::size_t skip_group(const std::vector<Token>& toks, std::size_t i)
{
    const std::string open = toks[i].text;
    const std::string close = open == "(" ? ")" : open == "[" ? "]" : open == "{" ? "}" : ">";
    int depth = 0;
    for (; i < toks.size(); ++i) {
        if (toks[i].text == open) ++depth;
        else if (toks[i].text == close && --depth == 0) return i + 1;
        else if (open == "<" && (toks[i].text == ";" || toks[i].text == "{")) return i;
    }
    return toks.size();
}

// after the ")" closing a parameter list at TOKS[i-1]: the index of the "{"
// opening the body when this is a function definition, else npos
std::size_t body_after_params(const std::vector<Token>& toks, std::size_t i)
{
    static const std::unordered_set<std::string> trailing = {"const", "volatile", "override", "final", "&",
                                                             "&&", "mutable", "constexpr"};
    while (i < toks.size()) {
        const std::string& t = toks[i].text;
        if (t == "{") return i;
        if (trailing.count(t)) {
            ++i;
        } else if (t == "noexcept" || t == "throw" || t == "__attribute__" || t == "requires") {
            ++i;
            if (i < toks.size() && toks[i].text == "(") i = skip_group(toks, i);
        } else if (t == "[" && i + 1 < toks.size() && toks[i + 1].text == "[") {
            i = skip_group(toks, i);
        } else if (t == "->") {
            // trailing return type: up to the "{"
            ++i;
            while (i < toks.size() && toks[i].text != "{" && toks[i].text != ";" && toks[i].text != "=") {
                if (toks[i].text == "<" || toks[i].text == "(") i = skip_group(toks, i);
                else ++i;
            }
        } else if (t == ":") {
            // constructor initializer list: name(...) or name{...}, separated by commas
            ++i;
            for (;;) {
                while (i < toks.size() && (is_ident(toks[i].text) || toks[i].text == "::")) ++i;
                if (i < toks.size() && toks[i].text == "<") i = skip_group(toks, i);
                if (i >= toks.size() || (toks[i].text != "(" && toks[i].text != "{")) return std::string::npos;
                i = skip_group(toks, i);
                if (i < toks.size() && toks[i].text == ",") {
                    ++i;
                    continue;
                }
                return i < toks.size() && toks[i].text == "{" ? i : std::string::npos;
            }
        } else if (is_ident(t) && keywords().count(t) == 0) {
            ++i; // macros such as Q_DECL_NOEXCEPT or MY_API
        } else {
            return std::string::npos;
        }
    }
    return std::string::npos;
}

} // namespace

UnitRecord extract_builtin(const SourceUnit& unit, const ProjectFilter& filter)
{
    UnitRecord rec;
    rec.file = unit.file;
    rec.deps.emplace_back(unit.file, file_mtime(unit.file));
    auto text = read_file(unit.file);
    if (!text) {
        rec.errors = 1;
        rec.first_error = "cannot read " + unit.file;
        return rec;
    }
    std::vector<Token> toks = tokenize(strip_c_source(*text));
    bool project = filter.is_project(unit.file);

    struct Scope {
        // name pushed for qualified names (namespace or class), may be empty
        std::string name;
        // index in rec.functions when this brace opens a function body, else -1
        long function = -1;
    };
    std::vector<Scope> scopes;
    long current = -1;                  // function whose body we are in
    std::map<std::string, int> calls;   // its calls by name
    long pending_function = -1;         // function whose body "{" comes next
    std::size_t pending_brace = std::string::npos;

    auto qualifier = [&]() {
        std::string q;
        for (const auto& s : scopes)
            if (!s.name.empty()) q += s.name + "::";
        return q;
    };
    auto flush = [&]() {
        for (const auto& [name, n] : calls) rec.calls.push_back({rec.functions[current].usr, "name:" + name, n, false});
        calls.clear();
    };

    for (std::size_t i = 0; i < toks.size(); ++i) {
        const std::string& t = toks[i].text;
        if (t == "{") {
            Scope s;
            if (current >= 0) {
                // nested block inside a body
            } else if (i == pending_brace) {
                s.function = pending_function;
                current = pending_function;
            } else {
                // namespace / class / struct / union / enum / extern "C" / initializer
                std::size_t j = i;
                while (j > 0 && toks[j - 1].text != ";" && toks[j - 1].text != "{" && toks[j - 1].text != "}") --j;
                for (std::size_t k = j; k < i; ++k) {
                    const std::string& w = toks[k].text;
                    if (w == "namespace" || w == "class" || w == "struct" || w == "union") {
                        std::size_t m = k + 1;
                        while (m < i && (toks[m].text == "[" || toks[m].text == "]" || toks[m].text == "alignas"))
                            ++m;
                        if (m < i && is_ident(toks[m].text) && toks[m].text != "final") s.name = toks[m].text;
                        break;
                    }
                    if (w == "enum") break;
                }
            }
            scopes.push_back(s);
            continue;
        }
        if (t == "}") {
            if (!scopes.empty()) {
                if (scopes.back().function >= 0 && scopes.back().function == current) {
                    flush();
                    current = -1;
                }
                scopes.pop_back();
            }
            continue;
        }
        if (!is_ident(t) || i + 1 >= toks.size() || toks[i + 1].text != "(") continue;
        if (keywords().count(t)) continue;

        if (current >= 0) {
            ++calls[t];
            continue;
        }
        // outside bodies: a definition `[A::B::][~]name(params) ... {`
        std::size_t after = skip_group(toks, i + 1);
        std::size_t body = body_after_params(toks, after);
        if (body == std::string::npos) continue;
        std::string name = t;
        std::size_t k = i;
        if (k > 0 && toks[k - 1].text == "~") {
            name = "~" + name;
            --k;
        }
        std::string written;
        while (k >= 2 && toks[k - 1].text == "::" && is_ident(toks[k - 2].text)) {
            written = toks[k - 2].text + "::" + written;
            k -= 2;
        }
        FunctionNode f;
        f.name = name;
        f.qualified = qualifier() + written + name;
        f.usr = "builtin:" + f.qualified;
        f.file = unit.file;
        f.line = toks[i].line;
        f.project = project;
        f.defined = true;
        pending_function = static_cast<long>(rec.functions.size());
        pending_brace = body;
        rec.functions.push_back(std::move(f));
        i = body - 1; // the "{" is handled next
    }
    return rec;
}

// ---- driver -------------------------------------------------------------------------

AnalysisOptions analysis_options(const Project& p)
{
    AnalysisOptions o;
    o.backend = p.extra("analysis", "callgraph_backend", "clang");
    if (o.backend != "builtin") o.backend = "clang";
    o.exclude = split_words(p.extra("analysis", "exclude", ""));
    return o;
}

AnalysisResult analyze_project(const Project& p, const LibraryCatalog& catalog, const AnalysisOptions& opts,
                               const std::function<void(const AnalysisProgress&)>& progress,
                               const std::atomic<bool>* cancel)
{
    AnalysisResult res;
    res.backend = opts.backend;
    if (res.backend == "clang" && !libclang_available()) {
        res.backend = "builtin";
        res.warnings.push_back("built without libclang: using the approximate built-in scanner");
    }
    bool builtin = res.backend == "builtin";
    ProjectFilter filter = make_project_filter(p, catalog, opts.exclude);
    UnitList list = collect_units(p, filter);
    res.flags_from = list.flags_from;
    for (auto& w : list.warnings) res.warnings.push_back(std::move(w));
    if (builtin) {
        // headers hold inline functions and class bodies
        for (const auto& h : project_files(p, filter, true)) list.units.push_back({h, {}, true});
    }

    fs::path cache_file = callgraph_cache_path(p.root);
    CallGraphCache cache;
    if (!opts.force)
        if (auto old = CallGraphCache::load(cache_file); old && old->backend == res.backend) cache = std::move(*old);
    cache.backend = res.backend;

    // drop files that no longer exist, find the ones to parse
    std::set<std::string> wanted;
    for (const auto& u : list.units) wanted.insert(u.file);
    for (auto it = cache.units.begin(); it != cache.units.end();)
        it = wanted.count(it->first) ? std::next(it) : cache.units.erase(it);
    std::vector<std::pair<const SourceUnit*, std::string>> todo;
    for (const auto& u : list.units) {
        std::string hash = stable_hash(res.backend + "\x1f" + join(u.args, "\x1f"));
        auto it = cache.units.find(u.file);
        if (it != cache.units.end() && CallGraphCache::is_fresh(it->second, hash)) {
            ++res.reused;
            continue;
        }
        todo.emplace_back(&u, hash);
    }

    std::mutex mtx;
    std::atomic<std::size_t> next{0};
    std::size_t done = 0;
    unsigned threads = opts.threads ? opts.threads : std::max(1u, std::min(8u, std::thread::hardware_concurrency()));
    threads = static_cast<unsigned>(std::min<std::size_t>(threads, std::max<std::size_t>(todo.size(), 1)));
    auto worker = [&]() {
        for (;;) {
            if (cancel && cancel->load()) return;
            std::size_t k = next++;
            if (k >= todo.size()) return;
            const SourceUnit& u = *todo[k].first;
            UnitRecord rec = builtin ? extract_builtin(u, filter) : extract_with_clang(u, filter);
            rec.args_hash = todo[k].second;
            AnalysisProgress pr;
            {
                std::lock_guard<std::mutex> lock(mtx);
                cache.units[u.file] = std::move(rec);
                ++res.parsed;
                pr = {++done, todo.size(), u.file};
            }
            if (progress) progress(pr);
        }
    };
    std::vector<std::thread> pool;
    for (unsigned t = 1; t < threads; ++t) pool.emplace_back(worker);
    worker();
    for (auto& t : pool) t.join();
    res.cancelled = cancel && cancel->load();

    for (const auto& [path, r] : cache.units)
        if (r.errors)
            res.problems.push_back(fs::path(path).lexically_relative(p.root).string() + ": " +
                                   std::to_string(r.errors) + " error(s); first: " + r.first_error);
    if (!cache.save(cache_file)) res.warnings.push_back("could not write " + cache_file.string());
    res.graph = cache.build();
    return res;
}

} // namespace pgui
