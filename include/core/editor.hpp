// editor.hpp -- the user's code editor and what it needs from a project.
//
// * Editor presets: the command lines that open a file (at a line) in
//   common editors; the Settings dialog fills Settings::editor /
//   editor_line from one of them.
// * compile_commands.json for clangd (Emacs eglot/lsp-mode, VS Code, vim
//   plugins...): written without bear, from the flags the project's own
//   Makefile uses (`make --eval`, see collect_units()). With
//   `[editor] compile_commands = auto` (the default) project-gui rewrites it
//   when the project is opened or saved.
// * .dir-locals.el for Emacs: compile-command, the M-x gdb command line,
//   projectile commands.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace pgui {

struct Project;
struct UnitList;
class LibraryCatalog;

// A known editor.
struct EditorPreset {
    // stable id stored in settings.ini ("emacs", "vscode"...)
    std::string id;
    // shown in the Settings dialog
    std::string name;
    // open a file ({file}) / a file at a line ({file}, {line})
    std::string open, open_line;
    // runs inside a terminal window (vim, nano...)
    bool terminal = false;
    // program looked up on PATH to say whether it is installed
    std::string exe;
};

// every preset, "auto" first and "custom" last
const std::vector<EditorPreset>& editor_presets();

// (const std::string& id) the preset with ID, or nullptr
const EditorPreset* find_editor_preset(const std::string& id);

// (const Project& p) "auto" or "manual" ([editor] compile_commands)
std::string compile_commands_mode(const Project& p);

// (const Project& p, const UnitList& units)
// the text of compile_commands.json for UNITS (compiler of P's toolchain)
std::string compile_commands_json(const Project& p, const UnitList& units);

// What write_compile_commands() did.
struct CompdbResult {
    bool ok = false;
    std::size_t entries = 0;
    // where the flags came from ("Makefile" or "project settings")
    std::string flags_from;
    std::string error;
    std::vector<std::string> warnings;
};

// (const Project& p, const LibraryCatalog& catalog)
// writes ROOT/compile_commands.json from the Makefile's flags (runs make: call
// it off the GUI thread)
CompdbResult write_compile_commands(const Project& p, const LibraryCatalog& catalog);

// State of ROOT/compile_commands.json.
struct CompdbStatus {
    bool exists = false;
    std::size_t entries = 0;
    // source files of the project that it does not list
    std::size_t missing = 0;
    // older than project.pgui, the Makefile or .pgui/config.mk
    bool outdated = false;
};

// (const Project& p, const LibraryCatalog& catalog) the state of compile_commands.json
CompdbStatus compile_commands_status(const Project& p, const LibraryCatalog& catalog);

// first line of a .dir-locals.el written by project-gui
extern const char* const kDirLocalsMarker;

// (const Project& p) the text of .dir-locals.el for P
std::string dir_locals_el(const Project& p);

// (const Project& p)
// writes ROOT/.dir-locals.el unless it exists and was not written by
// project-gui; returns an error message or ""
std::string write_dir_locals(const Project& p);

} // namespace pgui
