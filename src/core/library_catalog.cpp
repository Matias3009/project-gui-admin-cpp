// library_catalog.cpp -- loading, resolving and checking libraries.
#include "core/library_catalog.hpp"

#include "core/process.hpp"
#include "core/project.hpp"
#include "core/strings.hpp"

#include <algorithm>
#include <functional>
#include <set>

namespace pgui {

namespace fs = std::filesystem;

const char* to_string(LibraryKind k)
{
    switch (k) {
    case LibraryKind::PkgConfig: return "pkg-config";
    case LibraryKind::ConfigTool: return "config-tool";
    case LibraryKind::Vendored: return "vendored";
    case LibraryKind::Flags: break;
    }
    return "flags";
}

LibraryKind library_kind_from(const std::string& s)
{
    if (s == "pkg-config") return LibraryKind::PkgConfig;
    if (s == "config-tool") return LibraryKind::ConfigTool;
    if (s == "vendored") return LibraryKind::Vendored;
    return LibraryKind::Flags;
}

bool Library::supports_c() const { return langs.empty() || contains(langs, "c"); }

Library library_from_section(const std::string& id, const IniSection& s)
{
    auto get = [&](const char* key) { return s.find(key).value_or(""); };
    Library lib;
    lib.id = id;
    lib.name = get("name");
    if (lib.name.empty()) lib.name = id;
    if (std::string c = get("category"); !c.empty()) lib.category = c;
    lib.description = get("description");
    lib.kind = library_kind_from(get("kind"));
    lib.pkgs = split_words(get("pkg"));
    lib.cflags = get("cflags");
    lib.libs = get("libs");
    lib.cflags_cmd = get("cflags_cmd");
    lib.libs_cmd = get("libs_cmd");
    lib.check_cmd = get("check");
    lib.git = get("git");
    lib.ref = get("ref");
    lib.dir = get("dir");
    if (lib.kind == LibraryKind::Vendored && lib.dir.empty()) lib.dir = "third_party/" + id;
    lib.sources = split_words(get("sources"));
    lib.includes = split_words(get("includes"));
    lib.requires_libs = split_words(get("requires"));
    lib.langs = split_words(get("langs"));
    lib.debian = get("debian");
    lib.gentoo = get("gentoo");
    lib.url = get("url");
    return lib;
}

void library_to_section(const Library& lib, IniSection& s)
{
    auto put = [&](const char* key, const std::string& v) {
        if (!v.empty()) s.set(key, v);
    };
    put("name", lib.name);
    put("category", lib.category);
    put("description", lib.description);
    s.set("kind", to_string(lib.kind));
    put("pkg", join(lib.pkgs));
    put("cflags", lib.cflags);
    put("libs", lib.libs);
    put("cflags_cmd", lib.cflags_cmd);
    put("libs_cmd", lib.libs_cmd);
    put("check", lib.check_cmd);
    put("git", lib.git);
    put("ref", lib.ref);
    put("dir", lib.dir);
    put("sources", join(lib.sources));
    put("includes", join(lib.includes));
    put("requires", join(lib.requires_libs));
    put("langs", join(lib.langs));
    put("debian", lib.debian);
    put("gentoo", lib.gentoo);
    put("url", lib.url);
}

LibraryCatalog LibraryCatalog::load(const fs::path& file)
{
    LibraryCatalog cat;
    if (auto ini = Ini::load(file)) cat.add_from_ini(*ini, false);
    return cat;
}

void LibraryCatalog::add_from_ini(const Ini& ini, bool custom)
{
    for (const auto& sec : ini.sections()) {
        std::string id;
        if (custom) {
            // in a manifest only [library.X] sections are libraries
            if (!starts_with(sec.name, "library.")) continue;
            id = sec.name.substr(8);
        } else {
            if (sec.name.empty()) continue;
            id = starts_with(sec.name, "library.") ? sec.name.substr(8) : sec.name;
        }
        if (id.empty()) continue;
        Library lib = library_from_section(id, sec);
        lib.custom = custom;
        libs_[id] = std::move(lib);
    }
}

LibraryCatalog LibraryCatalog::with_project(const Project& project) const
{
    LibraryCatalog copy = *this;
    copy.add_from_ini(project.raw, true);
    return copy;
}

const Library* LibraryCatalog::find(const std::string& id) const
{
    auto it = libs_.find(id);
    return it == libs_.end() ? nullptr : &it->second;
}

std::vector<const Library*> LibraryCatalog::all() const
{
    std::vector<const Library*> out;
    for (const auto& [id, lib] : libs_) out.push_back(&lib);
    std::sort(out.begin(), out.end(), [](const Library* a, const Library* b) {
        if (a->category != b->category) return a->category < b->category;
        return a->name < b->name;
    });
    return out;
}

std::vector<std::string> LibraryCatalog::categories() const
{
    std::set<std::string> cats;
    for (const auto& [id, lib] : libs_) cats.insert(lib.category);
    return {cats.begin(), cats.end()};
}

std::vector<std::string> LibraryCatalog::resolve(const std::vector<std::string>& ids) const
{
    std::vector<std::string> order;
    std::set<std::string> visiting;
    std::function<void(const std::string&)> visit = [&](const std::string& id) {
        if (contains(order, id) || visiting.count(id)) return; // done, or a cycle
        visiting.insert(id);
        if (const Library* lib = find(id))
            for (const auto& dep : lib->requires_libs) visit(dep);
        visiting.erase(id);
        order.push_back(id);
    };
    for (const auto& id : ids) visit(id);
    return order;
}

Availability LibraryCatalog::check(const Library& lib, const fs::path& project_root) const
{
    if (lib.kind == LibraryKind::Vendored) {
        std::error_code ec;
        if (!project_root.empty() && fs::is_directory(project_root / lib.dir, ec))
            return {true, "fetched in " + lib.dir};
        if (!find_executable("git")) return {false, "needs git to fetch"};
        return {true, "not fetched yet (make deps)"};
    }
    if (lib.kind == LibraryKind::Flags) return {true, "system flags"};

    std::string cmd, key;
    if (lib.kind == LibraryKind::PkgConfig) {
        if (lib.pkgs.empty()) return {false, "no pkg-config name"};
        std::vector<std::string> quoted;
        for (const auto& p : lib.pkgs) quoted.push_back(shell_quote(p));
        cmd = "pkg-config --modversion " + join(quoted);
    } else {
        cmd = lib.check_cmd.empty() ? lib.cflags_cmd : lib.check_cmd;
        if (cmd.empty()) return {false, "no check command"};
    }
    if (auto it = cache_->find(cmd); it != cache_->end()) return it->second;

    ProcessResult r = run_command(cmd);
    Availability a;
    a.ok = r.ok();
    if (a.ok) {
        auto words = split_words(r.output);
        a.status = "installed";
        if (lib.kind == LibraryKind::PkgConfig && !words.empty()) a.status += " " + join(words);
        else if (words.size() == 1) a.status += " " + words[0];
    } else {
        a.status = "missing";
    }
    (*cache_)[cmd] = a;
    return a;
}

} // namespace pgui
