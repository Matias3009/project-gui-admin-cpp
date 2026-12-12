// makefile_gen.hpp -- turns project.pgui into Makefiles.
//
// The build of a managed project is split in three files so that the user
// keeps full control and project-gui can still rewrite its part freely:
//
//   Makefile          THE USER'S. Written once (from the template or a default)
//                     and never touched again. It contains:
//                         include .pgui/config.mk
//                         ...overrides...      (CXXFLAGS += -DFOO, RUN_ARGS := ...)
//                         include .pgui/rules.mk
//                         ...own targets...
//   .pgui/config.mk   GENERATED variables: toolchain, flags, directories and
//                     the flags of every library in [libraries] use = ...
//   .pgui/rules.mk    GENERATED standard rules: all, run, debug, profile, test,
//                     deps, compdb, info, clean, help, for every target kind.
//
// Because the overrides sit between the two includes, anything the user sets
// there wins over config.mk and is seen by rules.mk. If the user removes the
// includes, project-gui notices (check_main_makefile) and the GUI offers to
// put them back, but never does it silently.
#pragma once

#include "core/library_catalog.hpp"
#include "core/project.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace pgui {

// What write_build_files() did.
struct GenerateResult {
    // files written, relative to the project root
    std::vector<std::string> written;
    // problems worth showing (unknown library ids, missing packages...)
    std::vector<std::string> warnings;
};

// Whether the user's main Makefile still pulls in the generated files.
struct MainMakefileStatus {
    bool exists = false;
    bool includes_config = false;
    bool includes_rules = false;

    // true when the Makefile exists and includes both generated files
    bool ok() const { return exists && includes_config && includes_rules; }
};

// (const Project& project, const LibraryCatalog& catalog, std::vector<std::string>* warnings)
// the text of .pgui/config.mk; problems are appended to WARNINGS when given
std::string generate_config_mk(const Project& project, const LibraryCatalog& catalog,
                               std::vector<std::string>* warnings = nullptr);

// the text of .pgui/rules.mk (the same for every project; it reads config.mk)
std::string generate_rules_mk();

// (const Project& project)
// the default main Makefile for a project that has none (blank projects)
std::string default_main_makefile(const Project& project);

// (const Project& project, const LibraryCatalog& catalog)
// the lines of the managed block in .gitignore (build outputs, vendored dirs)
std::string gitignore_block(const Project& project, const LibraryCatalog& catalog);

// (const Project& project)
// true when the project keeps its vendored libraries in the repository
// ([build] bundle_deps = true): `make deps` drops the clones' .git and they
// are not git-ignored
bool bundles_libraries(const Project& project);

// (const std::string& existing, const std::string& block)
// EXISTING .gitignore text with its project-gui block replaced by BLOCK (or
// BLOCK appended); every line outside the block is kept as it is
std::string merge_gitignore(const std::string& existing, const std::string& block);

// (const Project& project, const LibraryCatalog& catalog)
// writes .pgui/config.mk, .pgui/rules.mk, .pgui/README.md, the .gitignore
// block, the main Makefile when it does not exist yet, and creates the
// project's standard directories and the .pgui/{analysis,debug,profile} dirs
GenerateResult write_build_files(const Project& project, const LibraryCatalog& catalog);

// (const std::filesystem::path& root)
// inspects ROOT/Makefile for the two include lines
MainMakefileStatus check_main_makefile(const std::filesystem::path& root);

// (const std::filesystem::path& root)
// adds the missing include lines to ROOT/Makefile (config.mk at the top,
// rules.mk after it); creates nothing if the file does not exist. Returns
// true when the file was changed.
bool repair_main_makefile(const std::filesystem::path& root);

} // namespace pgui
