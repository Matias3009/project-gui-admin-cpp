// widgets.hpp -- small Dear ImGui building blocks shared by the pages, so
// that every page lays out the same way and stays usable in a small window
// (~800x530): one field per line (label on the left, control stretched on
// the right), text that wraps to the available width, button rows that wrap
// instead of forcing a horizontal scroll bar.
#pragma once

#include "core/run_targets.hpp"

#include <imgui.h>

#include <string>
#include <vector>

namespace pgui::ui {

// ---- colours (status texts; apply_theme() picks dark or light variants) ------

inline ImVec4 kError{0.93f, 0.42f, 0.40f, 1.0f};
inline ImVec4 kWarning{0.95f, 0.66f, 0.28f, 1.0f};
inline ImVec4 kOk{0.46f, 0.80f, 0.52f, 1.0f};
inline ImVec4 kCommand{0.52f, 0.66f, 0.96f, 1.0f};
inline ImVec4 kLaunch{0.66f, 0.62f, 0.90f, 1.0f};

// ---- fonts ------------------------------------------------------------------

// The fonts loaded at start-up (any may be the ImGui default font).
struct Fonts {
    ImFont* regular = nullptr;
    ImFont* bold = nullptr;
    ImFont* mono = nullptr;
};

// the fonts of the application
Fonts& fonts();

// loads the system's sans, bold sans and monospace fonts (asked to
// fontconfig with fc-match); falls back to ImGui's built-in font
void load_fonts();

// ---- text -------------------------------------------------------------------

// (const std::string& text) grey explanation text that wraps
void hint(const std::string& text);

// (const char* text) a tooltip for the last item, wrapped to a readable width
void tip(const char* text);
inline void tip(const std::string& text) { tip(text.c_str()); }

// (const std::string& text, const ImVec4* colour) text that wraps; COLOUR or the default
void text_wrapped(const std::string& text, const ImVec4* colour = nullptr);

// (const std::string& text, float scale) bold text, SCALE times the normal size
void heading(const std::string& text, float scale = 1.0f);

// (const char* title) a titled separator that starts a group of fields
void section(const char* title);

// ---- forms ------------------------------------------------------------------

// (const char* id) starts a two-column grid: labels left, controls right;
// false when it is clipped (then do not call end_form())
bool begin_form(const char* id);

// ends begin_form()
void end_form();

// (const char* label, const char* tip)
// starts a new "label  control" line; the next item fills the right column
void label(const char* label, const char* tip = nullptr);

// (const char* id, std::string& value, const char* hint, ImGuiInputTextFlags flags)
// a one-line text field as wide as the available space; true when edited
bool input(const char* id, std::string& value, const char* hint = nullptr, ImGuiInputTextFlags flags = 0);

// (const char* id, std::string& value, float height, ImGuiInputTextFlags flags)
// a multi-line text field; HEIGHT 0 = 4 lines; true when edited
bool input_multiline(const char* id, std::string& value, float height = 0, ImGuiInputTextFlags flags = 0);

// (const char* id, int& selected, const std::vector<std::string>& items)
// a drop-down list as wide as the available space; true when changed
bool combo(const char* id, int& selected, const std::vector<std::string>& items);

// (const char* id, std::string& value, const std::vector<std::string>& choices)
// a text field with a drop-down of suggestions (like a combo box with
// free text); true when edited or picked
bool combo_input(const char* id, std::string& value, const std::vector<std::string>& choices);

// (const char* text, const char* tip) a button sized to its text with an optional tooltip
bool button(const char* text, const char* tip = nullptr);

// Buttons laid out left to right that continue on the next line when the
// row is full.
class ButtonRow {
public:
    // (const char* text, const char* tip, bool enabled) adds a button; true when pressed
    bool button(const char* text, const char* tip = nullptr, bool enabled = true);

    // (float width) places the next custom item of WIDTH (call before it)
    void next(float width);

private:
    bool first_ = true;
};

// ---- splitters --------------------------------------------------------------

// (const char* id, float& size, float min, float max, bool vertical, float sign)
// a draggable bar between two panes. VERTICAL: a vertical bar dragged left
// and right (else horizontal, dragged up and down). Dragging changes SIZE by
// the mouse movement times SIGN (+1 for the pane before the bar, -1 for the
// one after it), clamped to [MIN, MAX]. True while dragged.
bool splitter(const char* id, float& size, float min, float max, bool vertical, float sign = 1.0f);

// ---- run targets ------------------------------------------------------------

// (const std::vector<RunTarget>& targets, const std::string& keep)
// the index of the target whose program is KEEP, else 0
int find_target(const std::vector<RunTarget>& targets, const std::string& keep);

// (const char* id, const std::vector<RunTarget>& targets, int& selected)
// a drop-down of the targets' labels (marking missing/outdated ones); true when changed
bool target_combo(const char* id, const std::vector<RunTarget>& targets, int& selected);

} // namespace pgui::ui
