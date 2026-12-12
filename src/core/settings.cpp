// settings.cpp -- load/save of settings.ini and launcher commands.
#include "core/settings.hpp"

#include "core/editor.hpp"
#include "core/ini.hpp"
#include "core/paths.hpp"
#include "core/process.hpp"
#include "core/strings.hpp"

namespace pgui {

namespace fs = std::filesystem;

Settings Settings::load()
{
    Settings s;
    s.projects_dir = (home_dir() / "Projects").string();
    auto ini = Ini::load(config_dir() / "settings.ini");
    if (!ini) return s;
    s.editor = ini->get("tools", "editor");
    s.terminal = ini->get("tools", "terminal");
    s.editor_line = ini->get("tools", "editor_line");
    s.editor_preset = ini->get("tools", "editor_preset", s.editor.empty() ? "auto" : "custom");
    s.editor_terminal = ini->get_bool("tools", "editor_terminal", false);
    s.debug_frontend = ini->get("tools", "debug_frontend", "terminal") == "emacs" ? "emacs" : "terminal";
    s.projects_dir = ini->get("paths", "projects_dir", s.projects_dir);
    s.default_toolchain = ini->get("defaults", "toolchain", s.default_toolchain);
    s.theme = ini->get("gui", "theme", s.theme);
    s.template_dirs = split(ini->get("paths", "template_dirs"), ':');
    remove_word(s.template_dirs, "");
    for (int i = 0; i < 10; ++i) {
        std::string r = ini->get("recent", std::to_string(i));
        if (!r.empty()) s.recent_projects.push_back(r);
    }
    return s;
}

bool Settings::save() const
{
    Ini ini;
    ini.set("tools", "editor", editor);
    ini.set("tools", "terminal", terminal);
    ini.set("tools", "editor_line", editor_line);
    ini.set("tools", "editor_preset", editor_preset);
    ini.set("tools", "editor_terminal", editor_terminal ? "true" : "false");
    ini.set("tools", "debug_frontend", debug_frontend);
    ini.set("paths", "projects_dir", projects_dir);
    ini.set("paths", "template_dirs", join(template_dirs, ":"));
    ini.set("defaults", "toolchain", default_toolchain);
    ini.set("gui", "theme", theme);
    for (std::size_t i = 0; i < recent_projects.size() && i < 10; ++i)
        ini.set("recent", std::to_string(i), recent_projects[i]);
    return ini.save(config_dir() / "settings.ini");
}

void Settings::add_recent(const fs::path& dir)
{
    std::string d = dir.string();
    remove_word(recent_projects, d);
    recent_projects.insert(recent_projects.begin(), d);
    if (recent_projects.size() > 10) recent_projects.resize(10);
}

void Settings::apply_editor_preset(const std::string& id)
{
    editor_preset = id;
    const EditorPreset* p = find_editor_preset(id);
    if (!p || id == "custom") return;
    editor = p->open;
    editor_line = p->open_line;
    editor_terminal = p->terminal;
}

std::string Settings::terminal_command(const std::string& cmd, bool hold) const
{
    // keep the window open after the program ends
    std::string held = hold ? cmd + "; echo; echo '[process exited with status '$?'; press Enter]'; read _" : cmd;
    std::string inner = "sh -c " + shell_quote(held);
    if (!terminal.empty()) {
        if (terminal.find("{cmd}") != std::string::npos)
            return replace_all(terminal, "{cmd}", inner);
        return terminal + " " + inner;
    }
    std::string env = env_or_empty("TERMINAL");
    if (!env.empty() && find_executable(env)) return env + " -e " + inner;
    struct Term { const char* exe; const char* flag; };
    static const Term terms[] = {
        {"kitty", ""}, {"alacritty", "-e"}, {"foot", ""}, {"wezterm", "start --"},
        {"konsole", "-e"}, {"gnome-terminal", "--"}, {"xfce4-terminal", "-x"},
        {"lxterminal", "-e"}, {"urxvt", "-e"}, {"st", "-e"}, {"xterm", "-e"},
    };
    for (const auto& t : terms) {
        if (find_executable(t.exe)) {
            std::string flag = t.flag;
            return std::string(t.exe) + (flag.empty() ? "" : " " + flag) + " " + inner;
        }
    }
    return "xterm -e " + inner;
}

std::string Settings::editor_command(const fs::path& file) const
{
    std::string f = shell_quote(file.string());
    if (!editor.empty()) {
        std::string cmd = editor.find("{file}") != std::string::npos ? replace_all(editor, "{file}", f) : editor + " " + f;
        return editor_terminal ? terminal_command(cmd, false) : cmd;
    }
    std::string ed = env_or_empty("VISUAL");
    if (ed.empty()) ed = env_or_empty("EDITOR");
    if (!ed.empty()) return terminal_command(ed + " " + f, false);
    return "xdg-open " + f;
}

std::string Settings::editor_line_command(const fs::path& file, int line) const
{
    std::string f = shell_quote(file.string());
    std::string l = std::to_string(line > 0 ? line : 1);
    if (!editor_line.empty()) {
        std::string cmd = replace_all(replace_all(editor_line, "{line}", l), "{file}", f);
        if (editor_line.find("{file}") == std::string::npos) cmd += " " + f;
        return editor_terminal ? terminal_command(cmd, false) : cmd;
    }
    // the editor program and its fixed arguments
    std::string base = editor;
    bool in_terminal = false;
    if (base.empty()) {
        base = env_or_empty("VISUAL");
        if (base.empty()) base = env_or_empty("EDITOR");
        in_terminal = true;
    }
    if (base.empty()) return editor_command(file);
    base = trim(replace_all(base, "{file}", ""));
    auto words = split_words(base);
    std::string exe = words.empty() ? "" : fs::path(words.front()).filename().string();
    std::string args;
    if (exe == "emacs" || exe == "emacsclient" || exe == "vim" || exe == "vi" || exe == "nvim" ||
        exe == "gvim" || exe == "nano" || exe == "micro" || exe == "kak" || exe == "gedit" ||
        exe == "gnome-text-editor" || exe == "mousepad" || exe == "pluma" || exe == "xed" || exe == "joe" ||
        exe == "mg" || exe == "jed") {
        args = "+" + l + " " + f;
    } else if (exe == "code" || exe == "codium" || exe == "code-oss" || exe == "cursor") {
        args = "-g " + f + ":" + l;
    } else if (exe == "kate" || exe == "kwrite") {
        args = "-l " + l + " " + f;
    } else if (exe == "subl" || exe == "zed" || exe == "hx" || exe == "helix") {
        args = f + ":" + l;
    } else {
        return editor_command(file);
    }
    std::string cmd = base + " " + args;
    return in_terminal || editor_terminal ? terminal_command(cmd, false) : cmd;
}

} // namespace pgui
