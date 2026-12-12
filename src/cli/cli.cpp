// cli.cpp -- implementation of the project-gui subcommands.
#include "cli/cli.hpp"

#include "core/callgraph_extract.hpp"
#include "core/editor.hpp"
#include "core/library_catalog.hpp"
#include "core/makefile_gen.hpp"
#include "core/paths.hpp"
#include "core/project.hpp"
#include "core/settings.hpp"
#include "core/strings.hpp"
#include "core/templates.hpp"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#ifndef PGUI_VERSION
#define PGUI_VERSION "0.1.0"
#endif

namespace pgui {

namespace fs = std::filesystem;

namespace {

const char* const kCommands[] = {"new", "regen", "import", "add-lib", "remove-lib", "libs",
                                 "templates", "info", "callgraph", "compdb", "dir-locals", "help", "--help", "-h", "--version"};

void usage()
{
    std::cout <<
        R"(project-gui )" PGUI_VERSION R"( -- manage C/C++ projects (Makefiles, libraries, git)

usage:
  project-gui                       open the GUI
  project-gui DIR                   open the GUI on the project in DIR
  project-gui new NAME [options]    create a project
      --dir DIR          where to create it (default: ./<name>)
      --template ID      start from a template (see `project-gui templates`)
      --lang c|c++       language of a blank project (default c++)
      --kind K           executable | static | shared | library (blank projects)
      --toolchain T      gcc | clang (default gcc)
      --lib ID           add a library (repeatable; see `project-gui libs`)
      --bundle-libs      clone the vendored (git) libraries now and keep
                         them in the project (committed, not git-ignored)
      --no-git           do not run git init
      --no-minidoc       do not copy tools/minidoc.el
      --no-sample        blank project without a hello-world source
  project-gui regen [DIR]           rewrite .pgui/config.mk and rules.mk
  project-gui import [DIR]          start managing an existing directory
  project-gui add-lib DIR ID...     add libraries to a project, then regen
  project-gui remove-lib DIR ID...  remove libraries, then regen
  project-gui libs [DIR]            list the library catalog (+ DIR's custom ones)
  project-gui templates             list the templates
  project-gui info [DIR]            summary of a project
  project-gui compdb [DIR]          write compile_commands.json (for clangd) without bear
  project-gui dir-locals [DIR]      write .dir-locals.el for Emacs (compile/gdb commands)
  project-gui callgraph [DIR] [options]   analyse the function call graph
      --focus NAME       only NAME and its neighbours
      --depth N          neighbour levels around --focus (default 2)
      --callers|--callees  one direction only (default both)
      --all              include functions outside the project
      --dot              print Graphviz DOT instead of a list
      --builtin          use the approximate scanner instead of libclang
      --force            ignore the cache (.pgui/analysis/callgraph.json)
)";
}

LibraryCatalog load_catalog() { return LibraryCatalog::load(data_dir() / "libraries.ini"); }

std::vector<fs::path> all_template_dirs()
{
    auto dirs = template_dirs();
    for (const auto& d : Settings::load().template_dirs) dirs.emplace_back(d);
    return dirs;
}

void print_lines(const std::vector<std::string>& lines, const char* prefix = "  ")
{
    for (const auto& l : lines) std::cout << prefix << l << "\n";
}

int cmd_regen(const fs::path& dir)
{
    Project p = Project::load(dir);
    GenerateResult g = write_build_files(p, load_catalog());
    std::cout << "regenerated " << join(g.written, ", ") << "\n";
    print_lines(g.warnings, "warning: ");
    MainMakefileStatus st = check_main_makefile(p.root);
    if (!st.ok())
        std::cout << "note: Makefile does not include "
                  << (!st.includes_config ? ".pgui/config.mk " : "")
                  << (!st.includes_rules ? ".pgui/rules.mk" : "") << "\n";
    return 0;
}

int cmd_new(const std::vector<std::string>& args)
{
    CreateOptions o;
    std::string tmpl_id, dir;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= args.size()) throw std::runtime_error(a + " needs a value");
            return args[++i];
        };
        if (a == "--dir") dir = next();
        else if (a == "--template") tmpl_id = next();
        else if (a == "--lang") o.language = language_from(next());
        else if (a == "--kind") o.kind = kind_from(next());
        else if (a == "--toolchain") o.toolchain = toolchain_from(next());
        else if (a == "--lib") o.libraries.push_back(next());
        else if (a == "--no-git") o.git_init = false;
        else if (a == "--bundle-libs") o.bundle_libraries = true;
        else if (a == "--no-minidoc") o.minidoc = false;
        else if (a == "--no-sample") o.sample_code = false;
        else if (starts_with(a, "--")) throw std::runtime_error("unknown option " + a);
        else if (o.name.empty()) o.name = a;
        else throw std::runtime_error("unexpected argument " + a);
    }
    if (o.name.empty()) throw std::runtime_error("new: missing NAME");
    o.dir = dir.empty() ? fs::current_path() / slugify(o.name) : fs::path(dir);

    std::vector<Template> templates = discover_templates(all_template_dirs());
    if (!tmpl_id.empty()) {
        o.tmpl = find_template(templates, tmpl_id);
        if (!o.tmpl) throw std::runtime_error("no template '" + tmpl_id + "'");
    }
    CreateResult r = create_project(o, load_catalog());
    print_lines(r.log);
    if (!r.ok) return 1;
    std::cout << "created " << r.dir.string() << "\n";
    return 0;
}

int cmd_libs(const std::string& dir)
{
    LibraryCatalog cat = load_catalog();
    fs::path root;
    if (!dir.empty()) {
        Project p = Project::load(dir);
        cat = cat.with_project(p);
        root = p.root;
    }
    std::string category;
    for (const Library* lib : cat.all()) {
        if (lib->category != category) {
            category = lib->category;
            std::cout << "\n" << category << "\n";
        }
        Availability a = cat.check(*lib, root);
        std::string id = lib->id;
        id.resize(std::max<std::size_t>(id.size(), 16), ' ');
        std::cout << "  " << (a.ok ? "+ " : "- ") << id << " " << lib->name << "  ["
                  << to_string(lib->kind) << ", " << a.status << "]" << (lib->custom ? " (custom)" : "")
                  << "\n";
    }
    return 0;
}

int cmd_templates()
{
    for (const Template& t : discover_templates(all_template_dirs())) {
        std::string id = t.id;
        id.resize(std::max<std::size_t>(id.size(), 22), ' ');
        std::cout << id << " " << to_string(t.language) << "  " << t.name;
        if (auto libs = t.libraries(); !libs.empty()) std::cout << "  [" << join(libs) << "]";
        std::cout << "\n    " << t.description << "\n";
    }
    return 0;
}

int cmd_info(const fs::path& dir)
{
    Project p = Project::load(dir);
    MainMakefileStatus st = check_main_makefile(p.root);
    std::cout << p.name << " " << p.version << "  (" << p.root.string() << ")\n"
              << "  " << to_string(p.language) << ", " << to_string(p.toolchain) << " ("
              << (p.language == Language::C ? p.cc() + " -std=" + p.c_std
                                            : p.cxx() + " -std=" + p.cxx_std)
              << "), " << to_string(p.kind) << " -> " << p.output_path() << "\n"
              << "  template:  " << (p.template_id.empty() ? "(blank)" : p.template_id) << "\n"
              << "  libraries: " << (p.libraries.empty() ? "(none)" : join(p.libraries)) << "\n"
              << "  Makefile:  " << (st.ok() ? "includes the generated files" : "NOT hooked up") << "\n";
    return 0;
}

int cmd_libs_edit(const std::vector<std::string>& args, bool add)
{
    if (args.size() < 2) throw std::runtime_error("usage: add-lib|remove-lib DIR ID...");
    Project p = Project::load(args[0]);
    LibraryCatalog cat = load_catalog().with_project(p);
    for (std::size_t i = 1; i < args.size(); ++i) {
        if (add && !cat.find(args[i])) throw std::runtime_error("unknown library " + args[i]);
        if (add) add_unique(p.libraries, args[i]);
        else remove_word(p.libraries, args[i]);
    }
    p.save();
    return cmd_regen(p.root);
}

} // namespace

bool is_cli_invocation(int argc, char** argv)
{
    if (argc < 2) return false;
    for (const char* c : kCommands)
        if (std::strcmp(argv[1], c) == 0) return true;
    return false;
}

int cmd_callgraph(const std::vector<std::string>& args)
{
    fs::path dir = fs::current_path();
    std::string focus;
    int depth = 2;
    CallDirection direction = CallDirection::Both;
    bool all = false, dot = false;
    std::string backend_override;
    bool force = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        auto value = [&]() {
            if (i + 1 >= args.size()) throw std::runtime_error(a + " needs a value");
            return args[++i];
        };
        if (a == "--focus") focus = value();
        else if (a == "--depth") depth = std::stoi(value());
        else if (a == "--callers") direction = CallDirection::Callers;
        else if (a == "--callees") direction = CallDirection::Callees;
        else if (a == "--all") all = true;
        else if (a == "--dot") dot = true;
        else if (a == "--builtin") backend_override = "builtin";
        else if (a == "--force") force = true;
        else if (starts_with(a, "-")) throw std::runtime_error("unknown option " + a);
        else dir = a;
    }
    Project p = Project::load(dir);
    AnalysisOptions opts = analysis_options(p);
    if (!backend_override.empty()) opts.backend = backend_override;
    opts.force = force;
    AnalysisResult r = analyze_project(p, load_catalog(), opts);
    for (const auto& w : r.warnings) std::cerr << "warning: " << w << "\n";
    for (const auto& w : r.problems) std::cerr << "problem: " << w << "\n";
    std::cerr << r.backend << " backend, flags from " << r.flags_from << ": " << r.parsed << " parsed, "
              << r.reused << " cached; " << r.graph.project_count() << " project functions, "
              << r.graph.edges.size() << " calls\n";

    CallGraph g = r.graph;
    if (!focus.empty()) {
        auto hits = g.find_by_name(focus);
        if (hits.empty()) throw std::runtime_error("no function named " + focus);
        g = g.subgraph(hits.front(), depth, direction, !all);
    } else if (!all) {
        g = g.project_only();
    }
    if (dot) {
        std::cout << g.to_dot(p.root);
        return 0;
    }
    auto rel = [&](const std::string& f) {
        fs::path r2 = fs::path(f).lexically_relative(p.root);
        return r2.empty() || *r2.begin() == ".." ? f : r2.string();
    };
    auto outs = g.out_edges();
    std::vector<std::size_t> order(g.nodes.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::sort(order.begin(), order.end(),
              [&](std::size_t a, std::size_t b) { return g.nodes[a].qualified < g.nodes[b].qualified; });
    for (std::size_t i : order) {
        const auto& n = g.nodes[i];
        std::cout << n.qualified << "  (" << rel(n.file) << ":" << n.line << ")\n";
        for (std::size_t e : outs[i]) {
            const auto& edge = g.edges[e];
            std::cout << "    -> " << g.nodes[edge.to].qualified;
            if (edge.sites > 1) std::cout << " x" << edge.sites;
            if (edge.indirect) std::cout << " (indirect)";
            std::cout << "\n";
        }
    }
    auto unreachable = r.graph.unreachable();
    if (focus.empty() && !unreachable.empty()) {
        std::cout << "\nnever called:";
        for (std::size_t i : unreachable) std::cout << " " << r.graph.nodes[i].qualified;
        std::cout << "\n";
    }
    return 0;
}

int run_cli(int argc, char** argv)
{
    std::vector<std::string> args(argv + 2, argv + argc);
    std::string cmd = argv[1];
    auto dir_arg = [&]() { return args.empty() ? fs::current_path() : fs::path(args[0]); };
    try {
        if (cmd == "help" || cmd == "--help" || cmd == "-h") {
            usage();
            return 0;
        }
        if (cmd == "--version") {
            std::cout << "project-gui " PGUI_VERSION "\n";
            return 0;
        }
        if (cmd == "new") return cmd_new(args);
        if (cmd == "regen") return cmd_regen(dir_arg());
        if (cmd == "import") {
            CreateResult r = import_project(dir_arg(), load_catalog());
            print_lines(r.log);
            return r.ok ? 0 : 1;
        }
        if (cmd == "add-lib") return cmd_libs_edit(args, true);
        if (cmd == "remove-lib") return cmd_libs_edit(args, false);
        if (cmd == "libs") return cmd_libs(args.empty() ? "" : args[0]);
        if (cmd == "templates") return cmd_templates();
        if (cmd == "info") return cmd_info(dir_arg());
        if (cmd == "callgraph") return cmd_callgraph(args);
        if (cmd == "compdb") {
            Project p = Project::load(dir_arg());
            CompdbResult r = write_compile_commands(p, load_catalog());
            for (const auto& w : r.warnings) std::cerr << "warning: " << w << "\n";
            if (!r.ok) throw std::runtime_error(r.error);
            std::cout << "wrote compile_commands.json: " << r.entries << " file(s), flags from " << r.flags_from << "\n";
            return 0;
        }
        if (cmd == "dir-locals") {
            Project p = Project::load(dir_arg());
            std::string err = write_dir_locals(p);
            if (!err.empty()) throw std::runtime_error(err);
            std::cout << "wrote .dir-locals.el\n";
            return 0;
        }
    } catch (const std::exception& e) {
        std::cerr << "project-gui: " << e.what() << "\n";
        return 1;
    }
    usage();
    return 2;
}

} // namespace pgui
