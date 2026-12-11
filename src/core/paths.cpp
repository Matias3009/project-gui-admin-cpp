// paths.cpp -- data and config directory resolution.
#include "core/paths.hpp"

#include "core/process.hpp"

#include <system_error>

#ifndef PGUI_DATA_DIR
#define PGUI_DATA_DIR "/usr/local/share/project-gui"
#endif

namespace pgui {

namespace fs = std::filesystem;

namespace {

// directory that holds the running executable (from /proc/self/exe)
fs::path exe_dir()
{
    std::error_code ec;
    fs::path exe = fs::read_symlink("/proc/self/exe", ec);
    return ec ? fs::path() : exe.parent_path();
}

bool has_catalog(const fs::path& dir)
{
    std::error_code ec;
    return !dir.empty() && fs::exists(dir / "libraries.ini", ec);
}

} // namespace

fs::path home_dir()
{
    std::string h = env_or_empty("HOME");
    return h.empty() ? fs::path("/tmp") : fs::path(h);
}

fs::path data_dir()
{
    std::vector<fs::path> candidates;
    if (std::string env = env_or_empty("PROJECT_GUI_DATA"); !env.empty())
        candidates.emplace_back(env);
    if (fs::path d = exe_dir(); !d.empty()) {
        candidates.push_back(d.parent_path() / "data");
        candidates.push_back(d.parent_path() / "share" / "project-gui");
    }
    candidates.emplace_back(PGUI_DATA_DIR);
    for (const auto& c : candidates)
        if (has_catalog(c)) return fs::weakly_canonical(c);
    return candidates.back();
}

fs::path config_dir()
{
    std::string xdg = env_or_empty("XDG_CONFIG_HOME");
    fs::path base = xdg.empty() ? home_dir() / ".config" : fs::path(xdg);
    return base / "project-gui";
}

fs::path user_data_dir()
{
    std::string xdg = env_or_empty("XDG_DATA_HOME");
    fs::path base = xdg.empty() ? home_dir() / ".local" / "share" : fs::path(xdg);
    return base / "project-gui";
}

std::vector<fs::path> template_dirs()
{
    return {data_dir() / "templates", user_data_dir() / "templates"};
}

} // namespace pgui
