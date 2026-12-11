// library_catalog.hpp -- the libraries a project can add with one click.
//
// The catalog is data/libraries.ini plus the [library.X] sections of the
// project's own manifest (custom libraries). Every entry has a KIND that
// says how the generated config.mk gets its flags:
//
//   pkg-config   pkg = sdl3 gl            flags from `pkg-config --cflags/--libs`
//   flags        cflags = -pthread        fixed flags (libm, libdl, pthreads...)
//                libs = -pthread -lm
//   config-tool  cflags_cmd = wx-config --cxxflags      flags printed by a tool
//                libs_cmd = wx-config --libs core,base
//                check = wx-config --version
//   vendored     git = https://...        source code cloned into the project
//                dir = third_party/imgui  (`make deps` clones it; its sources
//                sources = imgui.cpp ...   are compiled with the project but
//                includes = . backends     without the project's warnings)
//
// Common keys: name, category, description, requires (other ids added along),
// langs (c, c++), debian / gentoo (package names shown when missing), url.
#pragma once

#include "core/ini.hpp"

#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace pgui {

struct Project;

// How a library's flags are obtained (see the file comment).
enum class LibraryKind { PkgConfig, Flags, ConfigTool, Vendored };

// (LibraryKind k) "pkg-config", "flags", "config-tool" or "vendored"
const char* to_string(LibraryKind k);
// (const std::string& s) parses a kind name (anything unknown is flags)
LibraryKind library_kind_from(const std::string& s);

// One catalog entry.
struct Library {
    // unique id used in [libraries] use = ..., e.g. "sdl3"
    std::string id;
    // human name, e.g. "SDL 3"
    std::string name;
    // group shown in the GUI ("Graphics", "Terminal UI"...)
    std::string category = "Other";
    // one or two sentences about what it is
    std::string description;
    LibraryKind kind = LibraryKind::Flags;

    // pkg-config: package names
    std::vector<std::string> pkgs;
    // flags: fixed compile and link flags
    std::string cflags, libs;
    // config-tool: commands that print the flags, and a command that succeeds
    // when the tool is installed
    std::string cflags_cmd, libs_cmd, check_cmd;
    // vendored: repository, optional branch/tag, destination directory
    std::string git, ref, dir;
    // vendored: source files and include directories, relative to `dir`
    std::vector<std::string> sources, includes;

    // other library ids this one needs (imgui-sdl3 requires imgui and sdl3)
    std::vector<std::string> requires_libs;
    // languages it can be used from ("c", "c++"); empty means both
    std::vector<std::string> langs;
    // package names, shown to the user when the library is missing
    std::string debian, gentoo;
    // project home page
    std::string url;
    // true when the entry comes from the project's manifest, not the catalog
    bool custom = false;

    // true when the library can be used from C (langs is empty or lists "c")
    bool supports_c() const;
};

// Whether a library can be used right now on this machine / in this project.
struct Availability {
    // true when the flags can be produced (package installed, repo fetched...)
    bool ok = false;
    // short human status: "installed 3.4.14", "missing", "not fetched yet"...
    std::string status;
};

// The set of known libraries.
class LibraryCatalog {
public:
    // (const std::filesystem::path& file)
    // loads libraries.ini; an unreadable file gives an empty catalog
    static LibraryCatalog load(const std::filesystem::path& file);

    // (const Ini& ini, bool custom)
    // adds every [id] / [library.id] section of INI; entries with an id that is
    // already known replace the old one (a project can override the catalog)
    void add_from_ini(const Ini& ini, bool custom);

    // (const Project& project)
    // the catalog plus the project's custom [library.X] entries
    LibraryCatalog with_project(const Project& project) const;

    // (const std::string& id) the entry with ID, or nullptr
    const Library* find(const std::string& id) const;

    // every entry, sorted by category then name
    std::vector<const Library*> all() const;

    // the distinct categories, sorted
    std::vector<std::string> categories() const;

    // (const std::vector<std::string>& ids)
    // IDS plus everything they require, dependencies first, no duplicates;
    // unknown ids are kept (the generator reports them)
    std::vector<std::string> resolve(const std::vector<std::string>& ids) const;

    // (const Library& lib, const std::filesystem::path& project_root)
    // checks pkg-config / the config tool / whether the vendored dir exists.
    // Results of the system checks are cached for the life of the catalog.
    Availability check(const Library& lib, const std::filesystem::path& project_root) const;

    // forgets the results of check() (after installing a package)
    void clear_cache() const { cache_->clear(); }

private:
    // id -> entry
    std::map<std::string, Library> libs_;

    // command -> result of the system checks done by check(); shared by the
    // copies made with with_project(), so checks run once per session
    std::shared_ptr<std::map<std::string, Availability>> cache_ =
        std::make_shared<std::map<std::string, Availability>>();
};

// (const Library& lib)
// serializes LIB as the keys of an INI section (used to store custom
// libraries in project.pgui)
void library_to_section(const Library& lib, IniSection& section);

// (const std::string& id, const IniSection& section)
// builds a Library from the keys of SECTION
Library library_from_section(const std::string& id, const IniSection& section);

} // namespace pgui
