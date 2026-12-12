// test_core.cpp -- unit tests of the wx-free core (make test).
//
// A tiny self-made harness: CHECK(cond) records a failure with file:line and
// keeps going; the program exits 1 if anything failed. Tests that touch the
// filesystem work in a fresh directory under $TMPDIR (or /tmp).
#include "core/callgraph.hpp"
#include "core/callgraph_extract.hpp"
#include "core/debug_launch.hpp"
#include "core/editor.hpp"
#include "core/flamegraph.hpp"
#include "core/profile_runs.hpp"
#include "core/run_targets.hpp"
#include "core/graph_layout.hpp"
#include "core/ini.hpp"
#include "core/json.hpp"
#include "core/library_catalog.hpp"
#include "core/makefile_gen.hpp"
#include "core/paths.hpp"
#include "core/project.hpp"
#include "core/settings.hpp"
#include "core/strings.hpp"
#include "core/templates.hpp"

#include <unistd.h>

#include <algorithm>

#include <filesystem>
#include <fstream>
#include <functional>
#include <thread>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace pgui;

namespace {

int g_failures = 0;
int g_checks = 0;

#define CHECK(cond)                                                                    \
    do {                                                                               \
        ++g_checks;                                                                    \
        if (!(cond)) {                                                                 \
            ++g_failures;                                                              \
            std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK failed: " #cond "\n"; \
        }                                                                              \
    } while (0)

bool has(const std::string& text, const std::string& needle)
{
    return text.find(needle) != std::string::npos;
}

// a new empty directory for one test, removed by the destructor
struct TempDir {
    fs::path path;
    TempDir()
    {
        path = fs::temp_directory_path() / ("pgui-test-" + std::to_string(getpid()) + "-" +
                                            std::to_string(counter()++));
        fs::remove_all(path);
        fs::create_directories(path);
    }
    ~TempDir() { fs::remove_all(path); }
    static int& counter()
    {
        static int n = 0;
        return n;
    }
};

void test_strings()
{
    CHECK(trim("  a b \n") == "a b");
    CHECK(split_words(" sdl3  gl\timgui ") == (std::vector<std::string>{"sdl3", "gl", "imgui"}));
    CHECK(split("a: b ::c", ':') == (std::vector<std::string>{"a", "b", "", "c"}));
    CHECK(slugify("My App!") == "my-app");
    CHECK(slugify("***") == "project");
    CHECK(shell_quote("it's") == "'it'\\''s'");
    std::vector<std::string> v{"a"};
    CHECK(add_unique(v, "b") && !add_unique(v, "a") && v.size() == 2);
    CHECK(remove_word(v, "a") && v == std::vector<std::string>{"b"});
}

void test_ini()
{
    Ini ini = Ini::parse("top = 1\n# comment\n[a]\nx = hello world\ny=\n[b]\nflag = yes\nbroken line\n");
    CHECK(ini.get("", "top") == "1");
    CHECK(ini.get("a", "x") == "hello world");
    CHECK(ini.has("a", "y") && ini.get("a", "y").empty());
    CHECK(ini.get_bool("b", "flag", false));
    CHECK(ini.get("b", "missing", "def") == "def");
    CHECK(ini.errors().size() == 1);
    ini.set("c", "k", "v");
    Ini again = Ini::parse(ini.to_string());
    CHECK(again.get("a", "x") == "hello world");
    CHECK(again.get("c", "k") == "v");
    CHECK(again.sections().size() == ini.sections().size());
}

void test_project_roundtrip()
{
    TempDir t;
    Project p;
    p.root = t.path;
    p.name = "Round Trip";
    p.target = "round-trip";
    p.language = Language::C;
    p.toolchain = Toolchain::Clang;
    p.kind = TargetKind::Library;
    p.libraries = {"sdl3", "math"};
    p.extra_dirs = {"docs", "assets"};
    p.set_extra("myplugin", "setting", "42");
    p.save();

    CHECK(Project::is_project(t.path));
    Project q = Project::load(t.path);
    CHECK(q.name == "Round Trip");
    CHECK(q.language == Language::C);
    CHECK(q.toolchain == Toolchain::Clang);
    CHECK(q.kind == TargetKind::Library);
    CHECK(q.libraries == p.libraries);
    CHECK(q.extra_dirs == p.extra_dirs);
    CHECK(q.extra("myplugin", "setting") == "42"); // unknown sections survive
    CHECK(q.extra("debug", "debugger") == "gdb");   // module defaults written
    CHECK(q.cc() == "clang" && q.cxx() == "clang++");
    CHECK(q.output_path() == "lib/libround-trip.so");
}

LibraryCatalog catalog() { return LibraryCatalog::load(data_dir() / "libraries.ini"); }

void test_catalog()
{
    LibraryCatalog cat = catalog();
    CHECK(cat.find("sdl3") != nullptr);
    CHECK(cat.find("imgui") && cat.find("imgui")->kind == LibraryKind::Vendored);
    CHECK(cat.find("wxwidgets") && cat.find("wxwidgets")->kind == LibraryKind::ConfigTool);
    auto order = cat.resolve({"imgui-sdl3", "imgui-opengl3"});
    auto pos = [&](const std::string& id) {
        return std::find(order.begin(), order.end(), id) - order.begin();
    };
    CHECK(pos("imgui") < pos("imgui-sdl3"));
    CHECK(pos("sdl3") < pos("imgui-sdl3"));
    CHECK(pos("opengl") < pos("imgui-opengl3"));
    CHECK(std::count(order.begin(), order.end(), "imgui") == 1);

    // a project-local library overrides / extends the catalog
    Project p;
    p.raw.set("library.mylib", "kind", "flags");
    p.raw.set("library.mylib", "libs", "-lmylib");
    LibraryCatalog pc = cat.with_project(p);
    CHECK(pc.find("mylib") && pc.find("mylib")->custom && pc.find("mylib")->libs == "-lmylib");
    CHECK(cat.find("mylib") == nullptr);
}

void test_config_mk()
{
    Project p;
    p.name = "Gen";
    p.target = "gen";
    p.defines = "FOO BAR=2 -DBAZ";
    p.libraries = {"imgui-sdl3", "math", "nope"};
    std::vector<std::string> warnings;
    std::string mk = generate_config_mk(p, catalog(), &warnings);
    CHECK(has(mk, "TARGET       := gen"));
    CHECK(has(mk, "PKGS         := sdl3"));
    CHECK(has(mk, "LIB_LIBS     += -lm"));
    CHECK(has(mk, "DEFINES      := -DFOO -DBAR=2 -DBAZ"));
    CHECK(has(mk, "VENDOR_DIRS  := third_party/imgui"));
    CHECK(has(mk, "third_party/imgui/imgui.cpp"));
    CHECK(has(mk, "third_party/imgui/backends/imgui_impl_sdl3.cpp"));
    CHECK(has(mk, "VENDOR_GIT_third_party/imgui := https://github.com/ocornut/imgui.git"));
    CHECK(has(mk, "-isystem third_party/imgui -isystem third_party/imgui/backends"));
    CHECK(warnings.size() == 1 && has(warnings[0], "nope"));

    p.language = Language::C;
    p.libraries = {"fmt"};
    warnings.clear();
    generate_config_mk(p, catalog(), &warnings);
    CHECK(warnings.size() == 1 && has(warnings[0], "C++ only"));

    // bundled libraries: config.mk asks rules.mk to drop the clones' .git
    p.language = Language::Cxx;
    p.libraries = {"imgui-sdl3"};
    CHECK(!has(generate_config_mk(p, catalog(), nullptr), "BUNDLE_DEPS"));
    p.set_extra("build", "bundle_deps", "true");
    CHECK(bundles_libraries(p));
    CHECK(has(generate_config_mk(p, catalog(), nullptr), "BUNDLE_DEPS  := yes"));

    std::string rules = generate_rules_mk();
    CHECK(has(rules, "rm -rf $@/.git"));
    CHECK(has(rules, "\n\t$(CXX) $(ALL_CPPFLAGS)")); // recipes have real tabs
    CHECK(!has(rules, "\\t"));
}

void test_gitignore()
{
    Project p;
    p.libraries = {"stb"};
    std::string block = gitignore_block(p, catalog());
    CHECK(has(block, "/build/") && has(block, "/third_party/stb/"));
    {
        Project b = p;
        b.set_extra("build", "bundle_deps", "true"); // bundled: committed, not ignored
        std::string bb = gitignore_block(b, catalog());
        CHECK(has(bb, "/build/") && !has(bb, "/third_party/stb/"));
    }
    std::string user = "*.log\nsecret.txt\n";
    std::string merged = merge_gitignore(user, block);
    CHECK(has(merged, "*.log") && has(merged, "/build/"));
    // merging again replaces the block instead of appending a second one
    p.libraries.clear();
    std::string block2 = gitignore_block(p, catalog());
    std::string merged2 = merge_gitignore(merged, block2);
    CHECK(!has(merged2, "/third_party/stb/"));
    CHECK(has(merged2, "secret.txt"));
    CHECK(merge_gitignore(merged2, block2) == merged2);
}

void test_main_makefile()
{
    TempDir t;
    CHECK(!check_main_makefile(t.path).exists);
    write_file(t.path / "Makefile", "all:\n\techo hi\n");
    MainMakefileStatus st = check_main_makefile(t.path);
    CHECK(st.exists && !st.includes_config && !st.includes_rules);
    CHECK(repair_main_makefile(t.path));
    CHECK(check_main_makefile(t.path).ok());
    CHECK(has(*read_file(t.path / "Makefile"), "echo hi")); // user content kept
    CHECK(!repair_main_makefile(t.path));                  // nothing left to do
}

void test_validate()
{
    Project p;
    CHECK(p.validate().empty());
    for (const char* bad : {".", "./", "..", "/", "/tmp/x", "a/../..", ""}) {
        Project q;
        q.build_dir = bad;
        CHECK(!q.validate().empty());
    }
    Project same;
    same.bin_dir = "src";
    CHECK(!same.validate().empty());
    Project nested;
    nested.build_dir = "out/build";
    CHECK(nested.validate().empty());

    // the generator refuses to write anything for an unsafe project
    TempDir t;
    Project bad;
    bad.root = t.path;
    bad.build_dir = ".";
    GenerateResult g = write_build_files(bad, catalog());
    CHECK(g.written.empty() && !g.warnings.empty());
    CHECK(!fs::exists(t.path / ".pgui/rules.mk"));
}

void test_create_blank()
{
    TempDir t;
    CreateOptions o;
    o.name = "Blank One";
    o.dir = t.path / "blank-one";
    o.git_init = false;
    CreateResult r = create_project(o, catalog());
    CHECK(r.ok);
    CHECK(fs::exists(r.dir / "project.pgui"));
    CHECK(fs::exists(r.dir / "src/main.cpp"));
    CHECK(fs::exists(r.dir / ".pgui/config.mk"));
    CHECK(fs::exists(r.dir / ".pgui/rules.mk"));
    CHECK(fs::exists(r.dir / ".pgui/debug/gdbinit"));
    CHECK(fs::exists(r.dir / "tools/minidoc.el"));
    CHECK(check_main_makefile(r.dir).ok());
    CHECK(Project::load(r.dir).target == "blank-one");

    // the user's Makefile is never overwritten by a regen
    write_file(r.dir / "Makefile", *read_file(r.dir / "Makefile") + "\n# mine\n");
    write_build_files(Project::load(r.dir), catalog());
    CHECK(has(*read_file(r.dir / "Makefile"), "# mine"));

    // creating into a non-empty directory is refused
    CreateResult again = create_project(o, catalog());
    CHECK(!again.ok);
}

void test_templates()
{
    auto all = discover_templates({data_dir() / "templates"});
    CHECK(!all.empty());
    for (const auto& t : all) {
        CHECK(!t.name.empty());
        CHECK(fs::is_directory(t.dir / "files"));
        CHECK(fs::exists(t.dir / "files/Makefile"));
        CHECK(check_main_makefile(t.dir / "files").ok());
    }
    if (const Template* t = find_template(all, "cpp-hello")) {
        TempDir d;
        CreateOptions o;
        o.name = "From Template";
        o.dir = d.path / "x";
        o.tmpl = t;
        o.git_init = false;
        CreateResult r = create_project(o, catalog());
        CHECK(r.ok);
        Project p = Project::load(r.dir);
        CHECK(p.template_id == "cpp-hello");
        CHECK(!has(*read_file(r.dir / "README.md"), "{{NAME}}"));
    } else {
        CHECK(!"template cpp-hello missing");
    }
}

} // namespace

void test_json()
{
    auto j = Json::parse(R"({"a": [1, 2.5, "x\"y\né"], "b": {"c": true, "d": null}, "e": -3e2})");
    CHECK(j.has_value());
    if (!j) return;
    CHECK((*j)["a"].items().size() == 3);
    CHECK((*j)["a"].items()[1].as_number() == 2.5);
    CHECK((*j)["a"].items()[2].as_string() == "x\"y\n\xc3\xa9");
    CHECK((*j)["b"]["c"].as_bool() && (*j)["b"]["d"].is_null());
    CHECK((*j)["e"].as_int() == -300);
    CHECK((*j)["missing"].is_null());
    auto again = Json::parse(j->dump());
    CHECK(again && again->dump() == j->dump());
    std::string err;
    CHECK(!Json::parse("{\"a\": [1, 2}", &err) && has(err, "offset"));
    CHECK(!Json::parse("[1] x"));
    Json copy = *j;
    copy.set("new", 1);
    CHECK((*j)["new"].is_null() && copy["new"].as_int() == 1); // copies detach
}

void test_command_lines()
{
    CHECK(split_command_line("g++ -DX=\"a b\" 'it s' a\\ b -c") ==
          (std::vector<std::string>{"g++", "-DX=a b", "it s", "a b", "-c"}));
    std::string src = "int a; // f(1)\n/* g(2)\n */ char* s = \"h(3)\";\n#define M(x) x\nint k;";
    std::string out = strip_c_source(src);
    CHECK(out.size() == src.size());
    CHECK(!has(out, "f(1)") && !has(out, "g(2)") && !has(out, "h(3)") && !has(out, "define"));
    CHECK(has(out, "int a;") && has(out, "int k;"));
    CHECK(std::count(out.begin(), out.end(), '\n') == std::count(src.begin(), src.end(), '\n'));
    CHECK(stable_hash("abc") == stable_hash("abc") && stable_hash("abc") != stable_hash("abd"));
}

void test_editor_line()
{
    Settings s;
    s.editor = "emacsclient -n";
    CHECK(s.editor_line_command("/p/a b.c", 12) == "emacsclient -n +12 '/p/a b.c'");
    s.editor = "code {file}";
    CHECK(s.editor_line_command("/p/x.c", 3) == "code -g '/p/x.c':3");
    s.editor = "/usr/bin/kate";
    CHECK(s.editor_line_command("/p/x.c", 3) == "/usr/bin/kate -l 3 '/p/x.c'");
    s.editor = "someeditor";
    CHECK(s.editor_line_command("/p/x.c", 3) == "someeditor '/p/x.c'"); // unknown: no line
    s.editor_line = "myed --line {line} {file}";
    CHECK(s.editor_line_command("/p/x.c", 7) == "myed --line 7 '/p/x.c'");
}

// a graph: main -> a -> b -> b, main -> c (indirect), d unreachable, ext not project
CallGraph sample_graph()
{
    CallGraph g;
    for (const char* n : {"main", "a", "b", "c", "d", "ext"}) {
        FunctionNode f;
        f.usr = std::string("u:") + n;
        f.name = f.qualified = n;
        f.file = "/p/src/x.c";
        f.project = std::string(n) != "ext";
        f.defined = f.project;
        g.nodes.push_back(f);
    }
    g.edges = {{0, 1, 1, false}, {1, 2, 2, false}, {2, 2, 1, false}, {0, 3, 1, true}, {2, 5, 1, false}};
    return g;
}

void test_callgraph_model()
{
    CallGraph g = sample_graph();
    CHECK(g.find("u:b") == std::optional<std::size_t>(2));
    CHECK(g.find_by_name("c") == std::vector<std::size_t>{3});
    CallGraph s = g.subgraph(1, 1, CallDirection::Both, true);
    CHECK(s.nodes.size() == 3); // a, its caller main, its callee b
    CHECK(s.origin.size() == 3 && s.nodes[0].name == "a");
    CallGraph callees = g.subgraph(0, 5, CallDirection::Callees, true);
    CHECK(callees.nodes.size() == 4); // main a b c (ext left out)
    CHECK(g.subgraph(0, 5, CallDirection::Callees, false).nodes.size() == 5);
    CHECK(g.subgraph(2, 5, CallDirection::Callers, true).nodes.size() == 3); // b a main
    CHECK(g.project_only().nodes.size() == 5);
    auto un = g.unreachable();
    CHECK(un == std::vector<std::size_t>{4}); // d; self call of b does not count
    std::string dot = g.to_dot("/p");
    CHECK(has(dot, "digraph") && has(dot, "n0 -> n3 [style=dashed]") && has(dot, "label=\"2\"") &&
          has(dot, "src/x.c"));
}

void test_layout()
{
    // a cycle (0 -> 1 -> 2 -> 0), a long edge (0 -> 3 via 1 -> 4 -> 3 makes 0->3 span), a self loop
    LayoutInput in;
    in.count = 6;
    in.edges = {{0, 1}, {1, 2}, {2, 0}, {1, 4}, {4, 3}, {0, 3}, {5, 5}, {0, 5}};
    in.widths = {60, 80, 40, 120, 50, 70};
    LayoutResult r = layered_layout(in);
    CHECK(r.pos.size() == 6 && r.paths.size() == in.edges.size());
    CHECK(count_overlaps(in, r) == 0);
    CHECK(r.layer[0] < r.layer[1] && r.layer[1] < r.layer[4] && r.layer[4] < r.layer[3]);
    CHECK(r.paths[6].empty());                 // self loop
    CHECK(r.paths[5].size() >= 4);             // 0 -> 3 bends through virtual nodes
    CHECK(r.paths[2].size() >= 2);             // the reversed edge is still drawn
    if (r.paths[2].size() >= 2) CHECK(r.paths[2].front().y > r.paths[2].back().y); // it points up
    bool inside = true;
    for (const auto& p : r.pos) inside = inside && p.x >= 0 && p.x <= r.width && p.y >= 0 && p.y <= r.height;
    CHECK(inside);
    // a bigger random-ish graph stays overlap-free
    LayoutInput big;
    big.count = 120;
    for (std::size_t i = 0; i < big.count; ++i) {
        big.widths.push_back(40 + static_cast<double>((i * 37) % 90));
        big.edges.push_back({i / 3, i});
        big.edges.push_back({(i * 7) % big.count, (i * 13 + 5) % big.count});
    }
    LayoutResult rb = layered_layout(big);
    CHECK(count_overlaps(big, rb) == 0);
    CHECK(layered_layout(LayoutInput{}).pos.empty());
}

// the fixture copied to a temp dir, as a Project
Project fixture_project(const TempDir& t)
{
    fs::path src = fs::path(__FILE__).parent_path() / "fixtures" / "callgraph";
    fs::copy(src, t.path, fs::copy_options::recursive);
    Project p;
    p.root = t.path;
    p.name = "fixture";
    p.c_std = "c17";
    return p;
}

const FunctionNode* node_named(const CallGraph& g, const std::string& name)
{
    for (const auto& n : g.nodes)
        if (n.name == name || n.qualified == name) return &n;
    return nullptr;
}

const CallEdge* edge(const CallGraph& g, const std::string& from, const std::string& to)
{
    auto a = g.find_by_name(from), b = g.find_by_name(to);
    if (a.empty() || b.empty()) return nullptr;
    for (const auto& e : g.edges)
        if (e.from == a.front() && e.to == b.front()) return &e;
    return nullptr;
}

std::vector<std::string> names(const CallGraph& g, const std::vector<std::size_t>& idx)
{
    std::vector<std::string> out;
    for (std::size_t i : idx) out.push_back(g.nodes[i].name);
    std::sort(out.begin(), out.end());
    return out;
}

// sleeps past the file system's mtime granularity, then rewrites FILE
void touch_later(const fs::path& file)
{
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    auto text = read_file(file);
    write_file(file, *text + "\n");
}

void test_callgraph_builtin()
{
    TempDir t;
    Project p = fixture_project(t);
    LibraryCatalog cat;
    AnalysisOptions o;
    o.backend = "builtin";
    AnalysisResult r = analyze_project(p, cat, o);
    const CallGraph& g = r.graph;
    CHECK(r.backend == "builtin" && g.approximate);
    CHECK(r.parsed == 4 && r.reused == 0); // 3 sources + calc.h
    CHECK(node_named(g, "geo::total") && node_named(g, "geo::Square::area"));
    CHECK(edge(g, "main", "apply") && edge(g, "main", "a"));
    CHECK(edge(g, "a", "b") && edge(g, "a", "b")->sites == 2);
    CHECK(edge(g, "b", "b"));
    CHECK(!edge(g, "a", "c")); // inside a comment and a string
    CHECK(names(g, g.unreachable()) == (std::vector<std::string>{"c", "total", "twice"}));
    CHECK(fs::exists(callgraph_cache_path(p.root)));

    AnalysisResult again = analyze_project(p, cat, o);
    CHECK(again.parsed == 0 && again.reused == 4);
    CHECK(again.graph.edges.size() == g.edges.size());
    touch_later(p.root / "src/calc.c");
    AnalysisResult third = analyze_project(p, cat, o);
    CHECK(third.parsed == 1 && third.reused == 3);
    // the cache alone rebuilds the same graph
    auto cache = CallGraphCache::load(callgraph_cache_path(p.root));
    CHECK(cache && cache->build().edges.size() == g.edges.size());
}

void test_callgraph_clang()
{
    if (!libclang_available()) {
        std::cout << "      (built without libclang: skipped)\n";
        return;
    }
    TempDir t;
    Project p = fixture_project(t);
    LibraryCatalog cat;
    AnalysisOptions o;
    AnalysisResult r = analyze_project(p, cat, o);
    const CallGraph& g = r.graph;
    CHECK(r.backend == "clang" && !g.approximate);
    CHECK(r.parsed == 3);
    for (const auto& pr : r.problems) std::cerr << "      " << pr << "\n";
    CHECK(r.problems.empty());
    CHECK(edge(g, "main", "apply") && !edge(g, "main", "apply")->indirect);
    CHECK(edge(g, "main", "twice") && edge(g, "main", "twice")->indirect); // passed as a pointer
    CHECK(edge(g, "a", "b") && edge(g, "a", "b")->sites == 2);
    CHECK(edge(g, "b", "b"));
    const FunctionNode* pf = node_named(g, "printf");
    CHECK(pf && !pf->project && !pf->defined);
    // virtual call: the base method directly, the override indirectly
    CHECK(edge(g, "geo::total", "geo::Shape::area"));
    CHECK(edge(g, "geo::total", "geo::Square::area") && edge(g, "geo::total", "geo::Square::area")->indirect);
    const FunctionNode* b = node_named(g, "b");
    CHECK(b && b->defined && b->project && has(b->file, "calc.c") && b->line == 4);
    CHECK(names(g, g.unreachable()) == (std::vector<std::string>{"c", "total"})); // ~Shape is implicit

    AnalysisResult again = analyze_project(p, cat, o);
    CHECK(again.parsed == 0 && again.reused == 3);
    touch_later(p.root / "include/calc.h"); // included by calc.c and main.c
    auto stale = CallGraphCache::load(callgraph_cache_path(p.root));
    CHECK(stale && stale->stale_count() == 2);
    AnalysisResult third = analyze_project(p, cat, o);
    CHECK(third.parsed == 2 && third.reused == 1);
}

void test_flamegraph()
{
    std::ifstream in(fs::path(__FILE__).parent_path() / "fixtures" / "perf.script");
    Folded f = fold_perf_script(in);
    CHECK(total_samples(f) == 4);
    CHECK(f["lambda-calc;__libc_start_call_main;main;normalize;substitute"] == 2);
    CHECK(f.count("lambda-calc;__libc_start_call_main;main;std::vector<int, std::allocator<int> >::push_back(int const&)") == 1);
    CHECK(f.count("lambda-calc;main;[libc.so.6];entry_SYSCALL_64_[k]") == 1);
    CHECK(parse_folded(folded_to_text(f)) == f);

    SvgOptions o;
    o.title = "test <&>";
    std::string svg = render_svg(f, o);
    CHECK(starts_with(svg, "<?xml") && has(svg, "</svg>") && has(svg, "test &lt;&amp;&gt;"));
    // frames: all, lambda-calc, libc_start, main(x2 paths), normalize, substitute, push_back, [libc], entry
    std::size_t rects = 0;
    for (std::size_t pos = 0; (pos = svg.find("<rect class=\"f\"", pos)) != std::string::npos; ++pos) ++rects;
    CHECK(rects == 10);
    CHECK(has(svg, "data-d=\"0\" data-n=\"all\"") && has(svg, "data-w=\"4\""));
    CHECK(render_svg(f, o) == svg); // deterministic

    Folded before{{"p;main;slow", 3}, {"p;main;fast", 1}};
    Folded after{{"p;main;slow", 1}, {"p;main;fast", 3}};
    std::string diff = render_diff_svg(before, after);
    // slow lost share: blue (r=g, b=255); fast gained: red
    auto colour_of = [&](const std::string& name) {
        auto at = diff.find("data-n=\"" + name + "\"");
        auto fill = diff.find("fill=\"", at);
        return diff.substr(fill + 6, diff.find('"', fill + 6) - fill - 6);
    };
    CHECK(has(colour_of("slow"), ",255)") && starts_with(colour_of("fast"), "rgb(255,"));
}

void test_profile_runs()
{
    TempDir t;
    Project p;
    p.root = t.path;
    p.run_args = "examples/prelude.lc";
    ProfileOptions o = profile_options(p);
    CHECK(o.frequency == 999 && o.callgraph == "fp" && o.args == "examples/prelude.lc");
    ProfileRun r = create_run(p, "bin/lc-profile", o.args);
    CHECK(fs::is_directory(r.dir) && r.id.size() >= 15);
    r.seconds = 1.5;
    r.frequency = 999;
    CHECK(save_run(r));
    ProfileRun r2 = create_run(p, "bin/lc-profile", "");
    CHECK(r2.id != r.id);
    save_run(r2);
    auto runs = list_runs(p.root);
    CHECK(runs.size() == 2 && runs[0].id == r2.id); // newest first
    auto back = load_run(r.dir);
    CHECK(back && back->program == "bin/lc-profile" && back->args == "examples/prelude.lc" && back->seconds == 1.5);
    o.time_limit = 5;
    std::string rec = perf_record_command(p, r, o);
    CHECK(starts_with(rec, "timeout -s INT 5 perf record -F 999 --call-graph fp -o "));
    CHECK(has(rec, (t.path / "bin/lc-profile").string()) && has(rec, " examples/prelude.lc"));
    // rendering from a perf script copied into the run
    fs::copy_file(fs::path(__FILE__).parent_path() / "fixtures" / "perf.script", r.script());
    CHECK(render_run(r).empty() && r.samples == 4 && fs::exists(r.flame()) && fs::exists(r.folded()));
    CHECK(load_run(r.dir)->samples == 4);
    CHECK(!render_comparison(r2, r, t.path / "d.svg").empty()); // r2 has no folded.txt
    fs::copy_file(r.folded(), r2.folded());
    CHECK(render_comparison(r2, r, t.path / "d.svg").empty() && fs::exists(t.path / "d.svg"));
    CHECK(delete_run(r2) && !fs::exists(r2.dir));
    ProfileRun bogus;
    bogus.dir = t.path;
    CHECK(!delete_run(bogus) && fs::exists(t.path)); // never removes anything else
    CHECK(perf_permission_problem(2).empty() && has(perf_permission_problem(3), "sysctl"));
    CHECK(has(perf_install_problem("E: linux-perf-6.1 is not installed.\nperf not found for kernel 6.1", 1), "linux-perf"));
    CHECK(perf_install_problem("perf version 6.18", 0).empty());
}

void test_debugger()
{
    TempDir t;
    LibraryCatalog cat;
    CreateOptions co;
    co.name = "dbg";
    co.dir = t.path / "dbg";
    co.git_init = false;
    co.minidoc = false;
    CreateResult cr = create_project(co, cat);
    CHECK(cr.ok);
    Project p = Project::load(cr.dir);
    auto targets = run_targets(p, BuildVariant::Debug);
    CHECK(targets.size() == 1 && targets[0].program == "bin/dbg-debug" && !targets[0].exists);
    CHECK(targets[0].build == "make debug");
    CHECK(run_targets(p, BuildVariant::Profile)[0].program == "bin/dbg-profile");
    CHECK(has(variant_build_command(p, BuildVariant::Valgrind), "TARGET=dbg-valgrind"));
    write_file(cr.dir / "tests/test_x.cpp", "int main() { return 0; }\n");
    targets = run_targets(p, BuildVariant::Debug);
    CHECK(targets.size() == 2 && targets[1].program == "bin/tests/test_x" && has(targets[1].build, "bin/tests/test_x"));

    // a library: the examples, in the variant's subdirectory
    CreateOptions lo = co;
    lo.name = "mylib";
    lo.dir = t.path / "mylib";
    lo.kind = TargetKind::Library;
    CHECK(create_project(lo, cat).ok);
    Project lp = Project::load(lo.dir);
    auto lt = run_targets(lp, BuildVariant::Debug);
    CHECK(!lt.empty() && lt[0].program == "bin/debug/demo");

    std::vector<Breakpoint> bps = {{"src/main.cpp:3", true}, {"Greeter::greet", false}, {"main", true}};
    CHECK(save_breakpoints(p.root, bps));
    auto back = load_breakpoints(p.root);
    CHECK(back.size() == 3 && back[1].location == "Greeter::greet" && !back[1].enabled && back[2].enabled);
    std::string lldb = breakpoints_to_lldb(bps);
    CHECK(has(lldb, "breakpoint set --file src/main.cpp --line 3") && has(lldb, "--name main") &&
          !has(lldb, "greet"));
    CHECK(has(breakpoints_to_lldb({{"ns::f", true}}), "--name ns::f"));

    DebugOptions o = debug_options(p);
    o.args = "--name 'a b'";
    o.env = "FOO=1";
    std::string gdb = debugger_command(p, "bin/dbg-debug", o);
    CHECK(starts_with(gdb, "gdb -q -x "));
    CHECK(has(gdb, "breakpoints.gdb") && has(gdb, "'set environment FOO=1'"));
    CHECK(has(gdb, "--args " + shell_quote((p.root / "bin/dbg-debug").string()) + " --name 'a b'"));
    CHECK(has(debugger_command(p, "bin/dbg-debug", o, true), "gdb -q -i=mi"));
    o.debugger = "lldb";
    std::string l = debugger_command(p, "bin/dbg-debug", o);
    CHECK(has(l, "env " + shell_quote("FOO=1") + " lldb") && has(l, "breakpoints.lldb") && has(l, " -- "));
    CHECK(has(attach_command(p, 123, "bin/dbg-debug", o), "-p 123"));
    CHECK(has(valgrind_command(p, "bin/dbg-valgrind", o), "valgrind --leak-check=full"));
    std::string em = emacs_gdb_command("/p/x", "gdb -i=mi --args \"/p/a b\"");
    CHECK(has(em, "emacsclient -n --eval ") && has(em, "(gdb \"gdb -i=mi --args \\\"/p/a b\\\"\")") &&
          has(em, "default-directory \"/p/x/\"") && has(em, "|| exec emacs --eval"));
    CHECK(elisp_string("a\"b\\c") == "\"a\\\"b\\\\c\"");
    CHECK(has(ptrace_problem(1), "ptrace_scope=0") && ptrace_problem(0).empty());
    // the generated gdbinit stops at sanitizer reports
    CHECK(has(read_file(p.root / ".pgui/debug/gdbinit").value_or(""), "ASAN_OPTIONS"));
}

void test_editor_integration()
{
    TempDir t;
    LibraryCatalog cat;
    CreateOptions co;
    co.name = "ed";
    co.dir = t.path / "ed";
    co.git_init = false;
    co.minidoc = false;
    CHECK(create_project(co, cat).ok);
    Project p = Project::load(co.dir);
    CHECK(compile_commands_mode(p) == "auto");
    CHECK(!compile_commands_status(p, cat).exists);
    CompdbResult r = write_compile_commands(p, cat);
    CHECK(r.ok && r.entries == 1 && r.flags_from == "Makefile");
    auto json = Json::parse(read_file(p.root / "compile_commands.json").value_or(""));
    CHECK(json && json->items().size() == 1);
    if (json && !json->items().empty()) {
        const Json& e = json->items()[0];
        CHECK(e["file"].as_string() == (p.root / "src/main.cpp").string());
        const auto& args = e["arguments"].items();
        CHECK(!args.empty() && args[0].as_string() == "g++");
        bool std20 = false, abs_inc = false, mmd = false;
        for (const auto& a : args) {
            std20 = std20 || a.as_string() == "-std=c++20";
            abs_inc = abs_inc || a.as_string() == "-I" + (p.root / "include").string();
            mmd = mmd || a.as_string() == "-MMD";
        }
        CHECK(std20 && abs_inc && !mmd);
    }
    CompdbStatus st = compile_commands_status(p, cat);
    CHECK(st.exists && st.entries == 1 && st.missing == 0);
    write_file(p.root / "src/extra.cpp", "int extra() { return 1; }\n");
    CHECK(compile_commands_status(p, cat).missing == 1);

    CHECK(write_dir_locals(p).empty());
    std::string dl = read_file(p.root / ".dir-locals.el").value_or("");
    CHECK(starts_with(dl, kDirLocalsMarker) && has(dl, "compile-command") && has(dl, "gdb -q -i=mi"));
    write_file(p.root / ".dir-locals.el", ";; mine\n");
    CHECK(!write_dir_locals(p).empty() && read_file(p.root / ".dir-locals.el") == std::optional<std::string>(";; mine\n"));

    Settings s;
    s.apply_editor_preset("emacs");
    CHECK(s.editor_line_command("/p/x.c", 9) == "emacsclient -n -a emacs +9 '/p/x.c'");
    s.terminal = "xterm -e";
    s.apply_editor_preset("vim");
    CHECK(s.editor_terminal && starts_with(s.editor_line_command("/p/x.c", 9), "xterm -e sh -c "));
    CHECK(!has(s.editor_line_command("/p/x.c", 9), "press Enter"));
    CHECK(find_editor_preset("vscode") && !find_editor_preset("nope"));
}

int main()
{
    const std::vector<std::pair<const char*, std::function<void()>>> tests = {
        {"strings", test_strings},           {"ini", test_ini},
        {"project roundtrip", test_project_roundtrip},
        {"catalog", test_catalog},           {"config.mk", test_config_mk},
        {"gitignore", test_gitignore},       {"main Makefile", test_main_makefile},
        {"validate", test_validate},
        {"create blank", test_create_blank}, {"templates", test_templates},
        {"json", test_json},                 {"command lines", test_command_lines},
        {"callgraph model", test_callgraph_model}, {"layout", test_layout},
        {"editor at a line", test_editor_line},
        {"flamegraph", test_flamegraph},     {"profile runs", test_profile_runs},
        {"debugger", test_debugger},         {"editor integration", test_editor_integration},
        {"callgraph builtin", test_callgraph_builtin}, {"callgraph clang", test_callgraph_clang},
    };
    for (const auto& [name, fn] : tests) {
        int before = g_failures;
        fn();
        std::cout << (g_failures == before ? "ok    " : "FAIL  ") << name << "\n";
    }
    std::cout << g_checks << " checks, " << g_failures << " failed\n";
    return g_failures ? 1 : 0;
}
