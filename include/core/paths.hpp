// paths.hpp -- where project-gui finds its data and keeps its settings.
//
// Data (the library catalog and the templates) is searched in this order;
// the first directory that contains libraries.ini wins:
//
//   1. $PROJECT_GUI_DATA
//   2. <directory of the executable>/../data       (running from the source tree)
//   3. <directory of the executable>/../share/project-gui   (after make install)
//   4. PGUI_DATA_DIR, the path compiled in by the Makefile
//
// Templates are also read from the user's own directory,
// ~/.local/share/project-gui/templates, and from extra directories listed in
// the settings, so personal templates never need to go into this repo.
//
// Settings live in $XDG_CONFIG_HOME/project-gui/settings.ini
// (~/.config/project-gui/settings.ini).
#pragma once

#include <filesystem>
#include <vector>

namespace pgui {

// the directory with libraries.ini and templates/ (see the search order above)
std::filesystem::path data_dir();

// ~/.config/project-gui (honours $XDG_CONFIG_HOME)
std::filesystem::path config_dir();

// ~/.local/share/project-gui (honours $XDG_DATA_HOME)
std::filesystem::path user_data_dir();

// every directory that may hold templates: built-in first, then user ones
std::vector<std::filesystem::path> template_dirs();

// the user's home directory ($HOME)
std::filesystem::path home_dir();

} // namespace pgui
