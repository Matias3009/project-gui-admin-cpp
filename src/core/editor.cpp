// editor.cpp -- editor presets, compile_commands.json, .dir-locals.el.
#include "core/editor.hpp"

#include "core/callgraph.hpp"
#include "core/callgraph_extract.hpp"
#include "core/debug_launch.hpp"
#include "core/ini.hpp"
#include "core/json.hpp"
#include "core/project.hpp"
#include "core/run_targets.hpp"
#include "core/strings.hpp"

#include <algorithm>
#include <set>
#include <thread>

namespace pgui {

namespace fs = std::filesystem;

const std::vector<EditorPreset>& editor_presets()
{
    static const std::vector<EditorPreset> presets = {
        {"auto", "Automatic ($VISUAL / $EDITOR in a terminal, else xdg-open)", "", "", false, ""},
        {"emacs", "Emacs (emacsclient; starts Emacs when no server runs)", "emacsclient -n -a emacs {file}",
         "emacsclient -n -a emacs +{line} {file}", false, "emacsclient"},
        {"emacs-nw", "Emacs in a terminal (emacsclient -t)", "emacsclient -t -a 'emacs -nw' {file}",
         "emacsclient -t -a 'emacs -nw' +{line} {file}", true, "emacsclient"},
        {"nvim", "Neovim (in a terminal)", "nvim {file}", "nvim +{line} {file}", true, "nvim"},
        {"vim", "Vim (in a terminal)", "vim {file}", "vim +{line} {file}", true, "vim"},
        {"gvim", "gVim", "gvim {file}", "gvim +{line} {file}", false, "gvim"},
        {"helix", "Helix (in a terminal)", "hx {file}", "hx {file}:{line}", true, "hx"},
        {"nano", "nano (in a terminal)", "nano {file}", "nano +{line} {file}", true, "nano"},
        {"vscode", "Visual Studio Code", "code {file}", "code -g {file}:{line}", false, "code"},
        {"vscodium", "VSCodium", "codium {file}", "codium -g {file}:{line}", false, "codium"},
        {"kate", "Kate", "kate {file}", "kate -l {line} {file}", false, "kate"},
        {"gedit", "gedit / GNOME Text Editor", "gedit {file}", "gedit +{line} {file}", false, "gedit"},
        {"sublime", "Sublime Text", "subl {file}", "subl {file}:{line}", false, "subl"},
        {"zed", "Zed", "zed {file}", "zed {file}:{line}", false, "zed"},
        {"custom", "Custom (type the commands below)", "", "", false, ""},
    };
    return presets;
}

const EditorPreset* find_editor_preset(const std::string& id)
{
    for (const auto& p : editor_presets())
        if (p.id == id) return &p;
    return nullptr;
}

std::string compile_commands_mode(const Project& p)
{
    return p.extra("editor", "compile_commands", "auto") == "manual" ? "manual" : "auto";
}

std::string compile_commands_json(const Project& p, const UnitList& units)
{
    Json arr{Json::Array{}};
    for (const auto& u : units.units) {
        Json e;
        e.set("directory", p.root.string());
        e.set("file", u.file);
        Json args{Json::Array{}};
        args.push(u.cxx ? p.cxx() : p.cc());
        for (const auto& a : u.args) args.push(a);
        args.push("-c");
        args.push(u.file);
        e.set("arguments", args);
        arr.push(e);
    }
    // one entry per line keeps the file readable and diff-able
    std::string out = "[\n";
    const auto& items = arr.items();
    for (std::size_t i = 0; i < items.size(); ++i) out += "  " + items[i].dump() + (i + 1 < items.size() ? ",\n" : "\n");
    return out + "]\n";
}

CompdbResult write_compile_commands(const Project& p, const LibraryCatalog& catalog)
{
    CompdbResult r;
    ProjectFilter filter = make_project_filter(p, catalog, {});
    UnitList units = collect_units(p, filter, false);
    r.flags_from = units.flags_from;
    r.warnings = units.warnings;
    r.entries = units.units.size();
    // write then rename, so clangd never reads half a file
    fs::path tmp = p.root / "compile_commands.json.tmp";
    std::error_code ec;
    if (!write_file(tmp, compile_commands_json(p, units))) {
        r.error = "cannot write " + tmp.string();
        return r;
    }
    fs::rename(tmp, p.root / "compile_commands.json", ec);
    if (ec) {
        r.error = "cannot write compile_commands.json: " + ec.message();
        return r;
    }
    r.ok = true;
    return r;
}

CompdbStatus compile_commands_status(const Project& p, const LibraryCatalog& catalog)
{
    CompdbStatus st;
    fs::path file = p.root / "compile_commands.json";
    auto text = read_file(file);
    if (!text) return st;
    st.exists = true;
    std::set<std::string> listed;
    if (auto json = Json::parse(*text)) {
        for (const auto& e : json->items()) {
            fs::path f = e["file"].as_string();
            if (f.is_relative()) f = fs::path(e["directory"].as_string()) / f;
            listed.insert(f.lexically_normal().string());
        }
    }
    st.entries = listed.size();
    ProjectFilter filter = make_project_filter(p, catalog, {});
    for (const auto& f : project_source_files(p, filter))
        if (!listed.count(f)) ++st.missing;
    long long t = file_mtime(file);
    for (const fs::path& dep : {p.root / "project.pgui", p.root / "Makefile", p.root / ".pgui" / "config.mk"})
        if (file_mtime(dep) > t) st.outdated = true;
    return st;
}

const char* const kDirLocalsMarker =
    ";;; .dir-locals.el -- written by project-gui (Tools > Editor & clangd).";

std::string dir_locals_el(const Project& p)
{
    unsigned jobs = std::max(2u, std::thread::hardware_concurrency());
    std::string gdb;
    auto targets = run_targets(p, BuildVariant::Debug);
    if (!targets.empty()) gdb = debugger_command(p, targets.front().program, debug_options(p), true);
    std::string out = std::string(kDirLocalsMarker) +
                      "\n;;; project-gui rewrites it while the first line is unchanged; delete that line\n"
                      ";;; to keep your own edits.\n"
                      ";;; clangd (eglot / lsp-mode) reads compile_commands.json at the project root.\n"
                      "((nil . ((compile-command . " +
                      elisp_string("make -k -j" + std::to_string(jobs) + " ") + ")\n" +
                      "         (projectile-project-compilation-cmd . " + elisp_string("make -k") + ")\n" +
                      "         (projectile-project-run-cmd . " + elisp_string("make run") + ")\n" +
                      "         (projectile-project-test-cmd . " + elisp_string("make test") + ")";
    if (!gdb.empty()) out += "\n         (gud-gdb-command-name . " + elisp_string(gdb) + ")";
    return out + ")))\n";
}

std::string write_dir_locals(const Project& p)
{
    fs::path file = p.root / ".dir-locals.el";
    if (auto old = read_file(file); old && old->rfind(kDirLocalsMarker, 0) != 0)
        return ".dir-locals.el exists and was not written by project-gui: left as it is";
    return write_file(file, dir_locals_el(p)) ? "" : "cannot write " + file.string();
}

} // namespace pgui
