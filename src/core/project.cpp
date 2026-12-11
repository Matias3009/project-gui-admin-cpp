// project.cpp -- reading and writing project.pgui.
#include "core/project.hpp"

#include "core/strings.hpp"

#include <stdexcept>

namespace pgui {

namespace fs = std::filesystem;

const char* to_string(Language l) { return l == Language::C ? "c" : "c++"; }
const char* to_string(Toolchain t) { return t == Toolchain::Clang ? "clang" : "gcc"; }

const char* to_string(TargetKind k)
{
    switch (k) {
    case TargetKind::StaticLib: return "static";
    case TargetKind::SharedLib: return "shared";
    case TargetKind::Library: return "library";
    case TargetKind::Executable: break;
    }
    return "executable";
}

Language language_from(const std::string& s) { return s == "c" ? Language::C : Language::Cxx; }
Toolchain toolchain_from(const std::string& s)
{
    return s == "clang" ? Toolchain::Clang : Toolchain::Gcc;
}

TargetKind kind_from(const std::string& s)
{
    if (s == "static") return TargetKind::StaticLib;
    if (s == "shared") return TargetKind::SharedLib;
    if (s == "library") return TargetKind::Library;
    return TargetKind::Executable;
}

bool Project::is_project(const fs::path& dir)
{
    std::error_code ec;
    return fs::is_regular_file(dir / kManifestName, ec);
}

Project Project::load(const fs::path& root)
{
    auto ini = Ini::load(root / kManifestName);
    if (!ini) throw std::runtime_error("cannot read " + (root / kManifestName).string());

    Project p;
    p.root = fs::absolute(root).lexically_normal();
    if (!p.root.has_filename()) p.root = p.root.parent_path(); // "dir/" -> "dir"
    p.raw = *ini;
    const Ini& r = p.raw;

    p.name = r.get("project", "name", p.root.filename().string());
    p.version = r.get("project", "version", p.version);
    p.description = r.get("project", "description");
    p.template_id = r.get("project", "template");

    p.language = language_from(r.get("build", "language", "c++"));
    p.toolchain = toolchain_from(r.get("build", "toolchain", "gcc"));
    p.kind = kind_from(r.get("build", "kind", "executable"));
    p.target = r.get("build", "target", slugify(p.name));
    p.c_std = r.get("build", "c_std", p.c_std);
    p.cxx_std = r.get("build", "cxx_std", p.cxx_std);
    p.warnings = r.get("build", "warnings", p.warnings);
    p.optimize = r.get("build", "optimize", p.optimize);
    p.debug_optimize = r.get("build", "debug_optimize", p.debug_optimize);
    p.sanitizers = r.get("build", "sanitizers", p.sanitizers);
    p.profile_optimize = r.get("build", "profile_optimize", p.profile_optimize);
    p.defines = r.get("build", "defines");
    p.cppflags = r.get("build", "cppflags");
    p.cflags = r.get("build", "cflags");
    p.cxxflags = r.get("build", "cxxflags");
    p.ldflags = r.get("build", "ldflags");
    p.ldlibs = r.get("build", "ldlibs");
    p.run_args = r.get("build", "run_args");

    p.src_dir = r.get("dirs", "src", p.src_dir);
    p.include_dir = r.get("dirs", "include", p.include_dir);
    p.build_dir = r.get("dirs", "build", p.build_dir);
    p.bin_dir = r.get("dirs", "bin", p.bin_dir);
    p.lib_dir = r.get("dirs", "lib", p.lib_dir);
    p.examples_dir = r.get("dirs", "examples");
    p.tests_dir = r.get("dirs", "tests", p.tests_dir);
    p.extra_dirs = split_words(r.get("dirs", "extra"));
    p.include_dirs = split_words(r.get("dirs", "include_extra"));

    p.libraries = split_words(r.get("libraries", "use"));
    return p;
}

void Project::sync_to_raw()
{
    // The modeled keys are written into a fresh Ini in a fixed order, then
    // every other section/key of the old manifest is appended, so the file
    // always reads [project], [build], [dirs], [libraries], ... whatever the
    // order it was created in.
    Ini old = std::move(raw);
    raw = Ini();
    Ini& r = raw;
    r.set("project", "name", name);
    r.set("project", "version", version);
    r.set("project", "description", description);
    r.set("project", "template", template_id);

    r.set("build", "language", to_string(language));
    r.set("build", "toolchain", to_string(toolchain));
    r.set("build", "kind", to_string(kind));
    r.set("build", "target", target);
    r.set("build", "c_std", c_std);
    r.set("build", "cxx_std", cxx_std);
    r.set("build", "warnings", warnings);
    r.set("build", "optimize", optimize);
    r.set("build", "debug_optimize", debug_optimize);
    r.set("build", "sanitizers", sanitizers);
    r.set("build", "profile_optimize", profile_optimize);
    r.set("build", "defines", defines);
    r.set("build", "cppflags", cppflags);
    r.set("build", "cflags", cflags);
    r.set("build", "cxxflags", cxxflags);
    r.set("build", "ldflags", ldflags);
    r.set("build", "ldlibs", ldlibs);
    r.set("build", "run_args", run_args);

    r.set("dirs", "src", src_dir);
    r.set("dirs", "include", include_dir);
    r.set("dirs", "build", build_dir);
    r.set("dirs", "bin", bin_dir);
    r.set("dirs", "lib", lib_dir);
    r.set("dirs", "examples", examples_dir);
    r.set("dirs", "tests", tests_dir);
    r.set("dirs", "extra", join(extra_dirs));
    r.set("dirs", "include_extra", join(include_dirs));

    r.set("libraries", "use", join(libraries));

    for (const auto& sec : old.sections())
        for (const auto& [k, v] : sec.entries)
            if (!r.has(sec.name, k)) r.set(sec.name, k, v);

    // settings of the future tool modules: created with defaults so the user
    // can see (and edit) them before the modules exist
    if (!r.has("debug", "debugger")) r.set("debug", "debugger", "gdb");
    if (!r.has("debug", "args")) r.set("debug", "args", "");
    if (!r.has("profile", "tool")) r.set("profile", "tool", "perf");
    if (!r.has("profile", "frequency")) r.set("profile", "frequency", "999");
    if (!r.has("analysis", "callgraph_backend"))
        r.set("analysis", "callgraph_backend", "clang");
}

std::string Project::to_ini_text()
{
    sync_to_raw();
    return "# project.pgui -- project manifest, managed by project-gui.\n"
           "# Plain INI: safe to edit by hand while project-gui does not have the\n"
           "# project open. After editing, run `project-gui regen .` (or reopen it)\n"
           "# to rewrite .pgui/config.mk and .pgui/rules.mk.\n\n" +
           raw.to_string();
}

void Project::save()
{
    if (!write_file(root / kManifestName, to_ini_text()))
        throw std::runtime_error("cannot write " + (root / kManifestName).string());
}

std::string Project::cc() const { return toolchain == Toolchain::Clang ? "clang" : "gcc"; }
std::string Project::cxx() const { return toolchain == Toolchain::Clang ? "clang++" : "g++"; }

std::string Project::output_path() const
{
    switch (kind) {
    case TargetKind::Executable: return bin_dir + "/" + target;
    case TargetKind::StaticLib: return lib_dir + "/lib" + target + ".a";
    case TargetKind::SharedLib:
    case TargetKind::Library: return lib_dir + "/lib" + target + ".so";
    }
    return bin_dir + "/" + target;
}

std::vector<std::string> Project::validate() const
{
    std::vector<std::string> errors;
    auto relative_ok = [](const std::string& d) {
        if (d.empty() || d[0] == '/') return false;
        for (const auto& part : split(d, '/'))
            if (part == "..") return false;
        fs::path norm = fs::path(d).lexically_normal();
        return norm != "." && !norm.empty();
    };
    // these are removed by `make clean`: they must be real subdirectories
    for (const auto& [what, dir] : {std::pair{"build", build_dir}, {"bin", bin_dir}, {"lib", lib_dir}}) {
        if (!relative_ok(dir))
            errors.push_back(std::string(what) + " directory '" + dir +
                             "' must be a subdirectory of the project (make clean deletes it)");
        for (const auto& keep : {src_dir, include_dir, tests_dir, examples_dir})
            if (!keep.empty() && fs::path(dir).lexically_normal() == fs::path(keep).lexically_normal())
                errors.push_back(std::string(what) + " directory '" + dir +
                                 "' is also a source directory (make clean would delete it)");
    }
    if (src_dir.empty()) errors.push_back("the source directory is empty");
    if (target.empty() || target.find('/') != std::string::npos || target.find(' ') != std::string::npos)
        errors.push_back("target name '" + target + "' must be a plain file name");
    return errors;
}

std::vector<std::string> Project::standard_dirs() const
{
    std::vector<std::string> dirs;
    for (const std::string& d : {src_dir, include_dir, tests_dir, examples_dir})
        if (!d.empty()) add_unique(dirs, d);
    for (const auto& d : extra_dirs) add_unique(dirs, d);
    return dirs;
}

std::string Project::extra(const std::string& section, const std::string& key,
                           const std::string& def) const
{
    return raw.get(section, key, def);
}

void Project::set_extra(const std::string& section, const std::string& key,
                        const std::string& value)
{
    raw.set(section, key, value);
}

} // namespace pgui
