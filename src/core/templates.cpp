// templates.cpp -- template discovery, project creation and import.
#include "core/templates.hpp"

#include "core/makefile_gen.hpp"
#include "core/paths.hpp"
#include "core/process.hpp"
#include "core/strings.hpp"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <map>

namespace pgui {

namespace fs = std::filesystem;

std::vector<std::string> Template::libraries() const
{
    return split_words(ini.get("libraries", "use"));
}

std::vector<Template> discover_templates(const std::vector<fs::path>& dirs)
{
    std::map<std::string, Template> by_id;
    for (const auto& base : dirs) {
        std::error_code ec;
        if (!fs::is_directory(base, ec)) continue;
        for (const auto& entry : fs::directory_iterator(base, ec)) {
            fs::path ini_path = entry.path() / "template.ini";
            if (!entry.is_directory() || !fs::exists(ini_path)) continue;
            auto ini = Ini::load(ini_path);
            if (!ini) continue;
            Template t;
            t.id = entry.path().filename().string();
            t.dir = entry.path();
            t.ini = *ini;
            t.name = ini->get("template", "name", t.id);
            t.description = ini->get("template", "description");
            t.category = ini->get("template", "category", t.category);
            t.language = language_from(ini->get("template", "language", "c++"));
            try {
                t.order = std::stoi(ini->get("template", "order", "100"));
            } catch (...) {
                t.order = 100;
            }
            by_id[t.id] = std::move(t);
        }
    }
    std::vector<Template> out;
    for (auto& [id, t] : by_id) out.push_back(std::move(t));
    std::sort(out.begin(), out.end(), [](const Template& a, const Template& b) {
        return a.order != b.order ? a.order < b.order : a.name < b.name;
    });
    return out;
}

const Template* find_template(const std::vector<Template>& all, const std::string& id)
{
    for (const auto& t : all)
        if (t.id == id) return &t;
    return nullptr;
}

namespace {

std::string today(const char* fmt)
{
    std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    char buf[32];
    std::strftime(buf, sizeof buf, fmt, std::localtime(&now));
    return buf;
}

std::string substitute(std::string text, const Project& p)
{
    text = replace_all(text, "{{NAME}}", p.name);
    text = replace_all(text, "{{TARGET}}", p.target);
    text = replace_all(text, "{{DESCRIPTION}}", p.description);
    text = replace_all(text, "{{YEAR}}", today("%Y"));
    return replace_all(text, "{{DATE}}", today("%Y-%m-%d"));
}

bool dir_is_empty_or_missing(const fs::path& dir)
{
    std::error_code ec;
    if (!fs::exists(dir, ec)) return true;
    return fs::is_directory(dir, ec) && fs::is_empty(dir, ec);
}

std::string blank_readme(const Project& p)
{
    std::string run = p.kind == TargetKind::Executable ? "make run" : "make";
    return "# " + p.name + "\n\n" + (p.description.empty() ? "" : p.description + "\n\n") +
           "Managed with project-gui. Settings live in `project.pgui`; the generated build\n"
           "files are in `.pgui/`, and `Makefile` is yours to extend.\n\n"
           "```bash\n" + run + "        # build" + (run == "make run" ? " and run" : "") +
           "\nmake debug      # -O0 + AddressSanitizer/UBSan\nmake test       # programs in " +
           p.tests_dir + "/\nmake help       # every target\n```\n";
}

std::string blank_main(const Project& p)
{
    if (p.kind != TargetKind::Executable) return {};
    if (p.language == Language::C)
        return "// main.c -- entry point of " + p.name + ".\n"
               "#include <stdio.h>\n\n"
               "int main(void)\n{\n    printf(\"Hello from " + p.name + "!\\n\");\n    return 0;\n}\n";
    return "// main.cpp -- entry point of " + p.name + ".\n"
           "#include <iostream>\n\n"
           "int main()\n{\n    std::cout << \"Hello from " + p.name + "!\\n\";\n    return 0;\n}\n";
}

void git_init(const fs::path& dir, std::vector<std::string>& log)
{
    if (!find_executable("git")) {
        log.push_back("git not found: skipped git init");
        return;
    }
    if (fs::exists(dir / ".git")) {
        log.push_back("git: already a repository");
        return;
    }
    ProcessResult r = run_command("git init -q && git add -A", dir);
    if (!r.ok()) {
        log.push_back("git init failed: " + trim(r.output));
        return;
    }
    r = run_command("git commit -q -m 'Initial commit (created with project-gui)'", dir);
    log.push_back(r.ok() ? "git: repository created with an initial commit"
                         : "git: repository created; first commit failed (" + trim(r.output) +
                               "), commit from the Git tab");
}

// true when P uses a vendored (git) library
bool has_vendored(const Project& p, const LibraryCatalog& catalog)
{
    LibraryCatalog cat = catalog.with_project(p);
    for (const auto& id : cat.resolve(p.libraries))
        if (const Library* lib = cat.find(id); lib && lib->kind == LibraryKind::Vendored) return true;
    return false;
}

void copy_minidoc(const fs::path& dir, std::vector<std::string>& log)
{
    std::error_code ec;
    fs::path src = data_dir() / "tools" / "minidoc.el";
    if (!fs::exists(dir / "tools/minidoc.el", ec)) {
        fs::create_directories(dir / "tools", ec);
        fs::copy_file(src, dir / "tools/minidoc.el", ec);
        if (ec) log.push_back("minidoc.el not copied: " + ec.message());
    }
    if (!fs::exists(dir / ".minidoc", ec)) write_file(dir / ".minidoc", "");
}

} // namespace

CreateResult create_project(const CreateOptions& opts, const LibraryCatalog& catalog)
{
    CreateResult res;
    if (trim(opts.name).empty()) {
        res.log.push_back("the project needs a name");
        return res;
    }
    res.dir = fs::absolute(opts.dir).lexically_normal();
    if (!res.dir.has_filename()) res.dir = res.dir.parent_path();
    if (!dir_is_empty_or_missing(res.dir)) {
        res.log.push_back(res.dir.string() + " already exists and is not empty");
        return res;
    }
    std::error_code ec;
    fs::create_directories(res.dir, ec);
    if (ec) {
        res.log.push_back("cannot create " + res.dir.string() + ": " + ec.message());
        return res;
    }

    // start the manifest from the template's sections, then set the basics
    Project p;
    p.root = res.dir;
    if (opts.tmpl) {
        for (const auto& sec : opts.tmpl->ini.sections()) {
            if (sec.name == "template" || sec.name.empty()) continue;
            for (const auto& [k, v] : sec.entries) p.raw.set(sec.name, k, v);
        }
        write_file(res.dir / kManifestName, p.raw.to_string());
        p = Project::load(res.dir);
        p.template_id = opts.tmpl->id;
        p.language = opts.tmpl->language;
    } else {
        p.language = opts.language;
        p.kind = opts.kind;
        p.c_std = opts.c_std;
        p.cxx_std = opts.cxx_std;
    }
    p.name = trim(opts.name);
    if (!opts.tmpl || !p.raw.has("build", "target")) p.target = slugify(p.name);
    p.description = opts.description;
    p.toolchain = opts.toolchain;
    for (const auto& l : opts.libraries) add_unique(p.libraries, l);
    if (p.kind != TargetKind::Executable && p.examples_dir.empty() && !opts.tmpl)
        p.examples_dir = "examples";

    if (opts.tmpl) {
        fs::path files = opts.tmpl->dir / "files";
        fs::copy(files, res.dir, fs::copy_options::recursive | fs::copy_options::skip_existing, ec);
        if (ec) res.log.push_back("copying template files: " + ec.message());
        for (const auto& rel : split_words(opts.tmpl->ini.get("template", "substitute",
                                                              "Makefile README.md"))) {
            if (auto text = read_file(res.dir / rel))
                write_file(res.dir / rel, substitute(*text, p));
        }
        res.log.push_back("copied template '" + opts.tmpl->name + "'");
    } else {
        write_file(res.dir / "README.md", blank_readme(p));
        if (opts.sample_code) {
            std::string main_src = blank_main(p);
            std::string ext = p.language == Language::C ? ".c" : ".cpp";
            if (!main_src.empty()) {
                write_file(res.dir / p.src_dir / ("main" + ext), main_src);
            } else {
                // a library: one function, its header, and an example using it
                std::string hdr = p.language == Language::C ? ".h" : ".hpp";
                std::string fn = replace_all(p.target, "-", "_") + "_version";
                write_file(res.dir / p.include_dir / (p.target + hdr),
                           "// " + p.target + hdr + " -- public interface of " + p.name + ".\n"
                           "#pragma once\n\n" +
                           (p.language == Language::C ? "" : "extern \"C\" ") +
                           "// the library version, e.g. \"" + p.version + "\"\n"
                           "const char* " + fn + "(void);\n");
                write_file(res.dir / p.src_dir / (p.target + ext),
                           "// " + p.target + ext + " -- implementation of " + p.name + ".\n"
                           "#include \"" + p.target + hdr + "\"\n\n"
                           "const char* " + fn + "(void) { return \"" + p.version + "\"; }\n");
                write_file(res.dir / p.examples_dir / ("demo" + ext),
                           "// demo" + ext + " -- example program linked with the library.\n"
                           "#include \"" + p.target + hdr + "\"\n#include <stdio.h>\n\n"
                           "int main(void)\n{\n    printf(\"" + p.name + " %s\\n\", " + fn +
                           "());\n    return 0;\n}\n");
            }
        }
        res.log.push_back("wrote blank " + std::string(to_string(p.language)) + " skeleton");
    }
    if (opts.minidoc) copy_minidoc(res.dir, res.log);

    if (opts.bundle_libraries) p.set_extra("build", "bundle_deps", "true");
    try {
        p.save();
    } catch (const std::exception& e) {
        res.log.push_back(e.what());
        return res;
    }
    res.log.push_back("wrote project.pgui");
    GenerateResult g = write_build_files(p, catalog);
    res.log.push_back("generated " + join(g.written, ", "));
    for (const auto& w : g.warnings) res.log.push_back("warning: " + w);

    if (opts.bundle_libraries && opts.fetch_now && has_vendored(p, catalog)) {
        // the clones become part of the project before the first commit
        ProcessResult r = run_command("make deps", res.dir);
        res.log.push_back(r.ok() ? "bundled the vendored libraries (make deps)"
                                 : "make deps failed (run it again later): " + trim(r.output));
    }
    if (opts.git_init) git_init(res.dir, res.log);
    res.ok = true;
    return res;
}

CreateResult import_project(const fs::path& dir, const LibraryCatalog& catalog)
{
    CreateResult res;
    res.dir = fs::absolute(dir).lexically_normal();
    if (!res.dir.has_filename()) res.dir = res.dir.parent_path();
    std::error_code ec;
    if (!fs::is_directory(res.dir, ec)) {
        res.log.push_back(res.dir.string() + " is not a directory");
        return res;
    }
    if (Project::is_project(res.dir)) {
        res.log.push_back("already a project-gui project");
        res.ok = true;
        return res;
    }

    Project p;
    p.root = res.dir;
    p.name = res.dir.filename().string();
    p.target = slugify(p.name);
    // guess the layout: the first of these that exists is the source dir
    p.src_dir = ".";
    for (const char* cand : {"src", "source", "Sources", "lib"})
        if (fs::is_directory(res.dir / cand, ec)) {
            p.src_dir = cand;
            break;
        }
    p.include_dir = fs::is_directory(res.dir / "include", ec) ? "include" : "";
    bool has_cxx = false;
    if (p.src_dir != ".") {
        for (const auto& e : fs::recursive_directory_iterator(res.dir / p.src_dir, ec)) {
            std::string ext = e.path().extension().string();
            if (ext == ".cpp" || ext == ".cc" || ext == ".cxx") has_cxx = true;
        }
    } else {
        res.log.push_back("warning: no src/ directory; the sources are looked for in the whole "
                          "project (set [dirs] src to narrow it)");
        has_cxx = true;
    }
    p.language = has_cxx ? Language::Cxx : Language::C;
    p.save();
    res.log.push_back("wrote project.pgui (language " + std::string(to_string(p.language)) +
                      ", sources in " + p.src_dir + ")");

    bool had_makefile = fs::exists(res.dir / "Makefile", ec);
    GenerateResult g = write_build_files(p, catalog);
    res.log.push_back("generated " + join(g.written, ", "));
    for (const auto& w : g.warnings) res.log.push_back("warning: " + w);
    if (had_makefile)
        res.log.push_back("your Makefile was kept as it is. To use the generated rules, add "
                          "`include .pgui/config.mk` at its top and `include .pgui/rules.mk` "
                          "after your overrides (the Overview tab can add them for you)");
    res.ok = true;
    return res;
}

} // namespace pgui
