// theme.hpp -- the look of the GUI: built-in themes and theme sheets.
//
// Built-in themes: "dark" (default), "light" and "classic" (Dear ImGui's
// three styles, with rounded corners). A theme sheet is an INI file that
// starts from one of them and overrides sizes and colours:
//
//   [theme]
//   base = dark                  dark, light or classic
//   [style]
//   FrameRounding = 4            any ImGuiStyle float, or "x y" for sizes
//   WindowPadding = 8 8
//   [colors]
//   WindowBg = #1E1F22           #RRGGBB or #RRGGBBAA, ImGuiCol_ names
//
// Sheets are read from <data>/themes (shipped) and
// ~/.config/project-gui/themes (yours, they win). View > Theme lists them;
// View > Edit theme opens ImGui's style editor and saves the result as a
// sheet in the user directory.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace pgui {
struct Settings;
}

namespace pgui::ui {

// (float scale) the DPI factor applied on top of every theme
void set_ui_scale(float scale);

// the built-in themes, then the sheets found, without duplicates
std::vector<std::string> theme_names();

// ~/.config/project-gui/themes: where the editor saves sheets
std::filesystem::path user_themes_dir();

// (const std::string& name) the sheet called NAME (user directory first), or ""
std::filesystem::path theme_file(const std::string& name);

// (const std::string& name)
// applies the theme NAME (built-in or sheet); unknown names fall back to
// "dark" and return false
bool apply_theme(const std::string& name);

// (const std::string& name, std::string* error)
// writes the current style as the sheet NAME in user_themes_dir(); false on error
bool save_theme(const std::string& name, std::string* error);

// true when the current theme has a dark window background
bool theme_is_dark();

// (bool* open, Settings& settings)
// the "Edit theme" window: ImGui's style editor, and saving as a sheet
// (which becomes SETTINGS.theme)
void draw_theme_editor(bool* open, Settings& settings);

} // namespace pgui::ui
