// settings.hpp -- user preferences, kept in ~/.config/project-gui/settings.ini.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace pgui {

// The preferences shown in the Settings dialog, plus the recent projects.
struct Settings {
    // command that opens a file in the user's editor; "{file}" is replaced by
    // the path. Empty = $VISUAL / $EDITOR in a terminal, or xdg-open.
    std::string editor;
    // command that opens a file at a line; "{file}" and "{line}" are
    // replaced. Empty = derived from the editor command (editor_line_command())
    std::string editor_line;
    // the editor preset the commands came from (editor.hpp; "auto", "emacs",
    // "custom"...), only used to preselect the Settings dialog
    std::string editor_preset = "auto";
    // run the editor commands inside a terminal window (vim, nano...)
    bool editor_terminal = false;
    // where the debugger runs: "terminal" or "emacs" (M-x gdb through emacsclient)
    std::string debug_frontend = "terminal";
    // command that runs another command in a terminal window; "{cmd}" is
    // replaced by the command. Empty = auto-detect (see terminal_command()).
    std::string terminal;
    // where the New Project dialog proposes to create projects
    std::string projects_dir;
    // toolchain preselected for new projects ("gcc" or "clang")
    std::string default_toolchain = "gcc";
    // the GUI theme: a built-in one ("dark", "light", "classic") or the name
    // of a theme sheet in ~/.config/project-gui/themes/<name>.ini
    std::string theme = "dark";
    // more directories with templates
    std::vector<std::string> template_dirs;
    // most recent first, at most 10
    std::vector<std::string> recent_projects;

    // reads settings.ini (defaults for anything missing)
    static Settings load();

    // writes settings.ini; false on error
    bool save() const;

    // (const std::filesystem::path& dir)
    // moves DIR to the front of recent_projects
    void add_recent(const std::filesystem::path& dir);

    // (const std::string& cmd, bool hold)
    // a shell command that runs CMD in a new terminal window; with HOLD the
    // window stays open after CMD ends so its output can be read
    std::string terminal_command(const std::string& cmd, bool hold = true) const;

    // (const std::string& id) sets editor, editor_line and editor_terminal
    // from the preset ID (editor.hpp); "custom" keeps the commands
    void apply_editor_preset(const std::string& id);

    // (const std::filesystem::path& file)
    // a shell command that opens FILE in the user's editor
    std::string editor_command(const std::filesystem::path& file) const;

    // (const std::filesystem::path& file, int line)
    // a shell command that opens FILE at LINE: editor_line when set, else the
    // editor command with the line syntax of known editors (emacs, vim, nano,
    // VS Code, Kate, gedit, Sublime...), else the file without the line
    std::string editor_line_command(const std::filesystem::path& file, int line) const;
};

} // namespace pgui
