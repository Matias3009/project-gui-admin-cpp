// popups.hpp -- message boxes, questions and file choosers.
//
// Immediate-mode GUIs cannot block in "ShowModal()", so every question takes
// a callback that runs once the user answered. Requests are queued and
// shown one at a time as ImGui modal windows by draw(), which the main
// window calls once per frame at the top level. A request made while
// another modal window is open waits until it closes.
//
// The file and folder choosers are the desktop's own dialogs (SDL3: the
// xdg-desktop-portal, or zenity); when none is available they fall back to
// a text field where the path is typed.
#pragma once

#include <functional>
#include <string>
#include <vector>

struct SDL_Window;

namespace pgui::ui {

// How a question was answered.
enum class Answer { Yes, No, Cancel };

// (const std::string& title, const std::string& text) shows TEXT with an OK button
void message(const std::string& title, const std::string& text);

// (const std::string& title, const std::string& text, std::function<void()> on_yes)
// asks a yes/no question; ON_YES runs after Yes
void confirm(const std::string& title, const std::string& text, std::function<void()> on_yes);

// (const std::string& title, const std::string& text, std::function<void(Answer)> done)
// asks a yes/no/cancel question
void ask(const std::string& title, const std::string& text, std::function<void(Answer)> done);

// (const std::string& title, const std::string& label, const std::string& initial,
//  std::function<void(const std::string&)> done)
// asks for one line of text; DONE gets it (trimmed) after OK
void prompt(const std::string& title, const std::string& label, const std::string& initial,
            std::function<void(const std::string&)> done);

// (const std::string& title, const std::string& label, const std::vector<std::string>& items,
//  std::function<void(std::size_t)> done)
// asks to pick one of ITEMS; DONE gets its index after OK or a double-click
void choose(const std::string& title, const std::string& label, const std::vector<std::string>& items,
            std::function<void(std::size_t)> done);

// (const std::string& title, const std::string& start, std::function<void(const std::string&)> done)
// chooses an existing directory, starting in START
void pick_folder(const std::string& title, const std::string& start, std::function<void(const std::string&)> done);

// (const std::string& title, const std::string& start, std::function<void(const std::string&)> done)
// chooses an existing file, starting in START (a directory or a file)
void pick_file(const std::string& title, const std::string& start, std::function<void(const std::string&)> done);

// (const std::string& title, const std::string& start, const std::string& filter_name,
//  const std::string& pattern, std::function<void(const std::string&)> done)
// chooses where to save a file. START: a suggested path; PATTERN: extensions
// separated by ';' ("dot;gv"), described by FILTER_NAME
void pick_save_file(const std::string& title, const std::string& start, const std::string& filter_name,
                    const std::string& pattern, std::function<void(const std::string&)> done);

// (SDL_Window* window) the parent of the desktop dialogs (set once at start)
void set_dialog_parent(SDL_Window* window);

// draws the front request (main loop, top level, once per frame)
void draw_popups();

// true while one of these popups is shown or waiting
bool popups_pending();

} // namespace pgui::ui
