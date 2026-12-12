// templates.hpp -- project templates and project creation.
//
// A template is a directory with a template.ini and a files/ tree:
//
//   data/templates/cpp-sdl3-rects/
//   ├── template.ini        metadata + settings for the new project.pgui
//   └── files/              copied verbatim into the new project
//       ├── Makefile        the main Makefile (already includes .pgui/*.mk)
//       ├── README.md
//       ├── include/ src/ ...
//
// template.ini:
//
//   [template]
//   name = SDL3 rectangles
//   description = SDL3 window with clickable rectangles
//   category = Graphics
//   language = c++
//   order = 30                  sort key in the GUI
//   substitute = Makefile README.md   files where {{NAME}} etc. are replaced
//
//   [build] [dirs] [libraries] [library.X] ...
//       copied into the new project.pgui (same keys as project.pgui)
//
// Placeholders replaced in the `substitute` files: {{NAME}} (display name),
// {{TARGET}} (output name), {{DESCRIPTION}}, {{YEAR}}, {{DATE}}.
//
// A blank project is the same thing without a template: project-gui writes
// a default Makefile, a README and (optionally) a hello-world main.
#pragma once

#include "core/ini.hpp"
#include "core/library_catalog.hpp"
#include "core/project.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace pgui {

// One template found on disk.
struct Template {
    // directory name, e.g. "cpp-sdl3-rects"; stored as [project] template
    std::string id;
    std::string name;
    std::string description;
    std::string category = "Other";
    Language language = Language::Cxx;
    // sort key (lower first)
    int order = 100;
    // the template directory (contains template.ini and files/)
    std::filesystem::path dir;
    // the parsed template.ini
    Ini ini;

    // [libraries] use = ... of the template
    std::vector<std::string> libraries() const;
};

// (const std::vector<std::filesystem::path>& dirs)
// every template under DIRS, sorted by order then name; a template id found
// in a later directory replaces the earlier one (user templates win)
std::vector<Template> discover_templates(const std::vector<std::filesystem::path>& dirs);

// (const std::vector<Template>& all, const std::string& id)
// the template called ID, or nullptr
const Template* find_template(const std::vector<Template>& all, const std::string& id);

// Everything the "New project" dialog asks.
struct CreateOptions {
    // display name; the directory and target default to slugify(name)
    std::string name;
    // the new project's directory (must not exist or be empty)
    std::filesystem::path dir;
    // nullptr = blank project
    const Template* tmpl = nullptr;
    // blank projects: language, kind and standards (templates bring theirs)
    Language language = Language::Cxx;
    TargetKind kind = TargetKind::Executable;
    std::string c_std = "c17";
    std::string cxx_std = "c++20";
    // gcc or clang, for blank and template projects alike
    Toolchain toolchain = Toolchain::Gcc;
    // libraries added on top of the template's
    std::vector<std::string> libraries;
    std::string description;
    // blank projects: write src/main.c(pp) printing hello
    bool sample_code = true;
    // copy tools/minidoc.el and write .minidoc (the C/C++ docs convention)
    bool minidoc = true;
    // run git init and make a first commit
    bool git_init = true;
    // clone the vendored (git) libraries now and keep them as part of the
    // project (their .git removed, not git-ignored) instead of leaving them
    // to `make deps`; stored as [build] bundle_deps = true
    bool bundle_libraries = false;
    // with bundle_libraries: run `make deps` while creating, so the first
    // commit has the libraries (the GUI sets false and fetches in the background)
    bool fetch_now = true;
};

// What create_project() did, for the log panel.
struct CreateResult {
    bool ok = false;
    // absolute project directory
    std::filesystem::path dir;
    // human-readable steps and warnings
    std::vector<std::string> log;
};

// (const CreateOptions& opts, const LibraryCatalog& catalog)
// creates the project directory, copies the template (or writes the blank
// skeleton), writes project.pgui and the build files, and runs git init
CreateResult create_project(const CreateOptions& opts, const LibraryCatalog& catalog);

// (const std::filesystem::path& dir, const LibraryCatalog& catalog)
// turns an existing C/C++ directory into a managed project: writes
// project.pgui (guessing language and directories) and .pgui/*.mk. An
// existing Makefile is left untouched; the result log says how to hook it up.
CreateResult import_project(const std::filesystem::path& dir, const LibraryCatalog& catalog);

} // namespace pgui
