// strings.hpp -- small string helpers shared by the core and the GUI.
//
// Lists in project.pgui and libraries.ini are written as space-separated
// words ("sdl3 opengl imgui"), so split/join on whitespace are the most used
// helpers here.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace pgui {

// (std::string_view s)
// returns S without leading and trailing whitespace
std::string trim(std::string_view s);

// (std::string_view s)
// splits S on runs of whitespace; empty words are dropped
std::vector<std::string> split_words(std::string_view s);

// (std::string_view s, char sep)
// splits S on every SEP; every piece is trimmed, empty pieces are kept
std::vector<std::string> split(std::string_view s, char sep);

// (const std::vector<std::string>& words, std::string_view sep = " ")
// joins WORDS with SEP between them
std::string join(const std::vector<std::string>& words, std::string_view sep = " ");

// (std::string_view s, std::string_view prefix)
// true when S begins with PREFIX
bool starts_with(std::string_view s, std::string_view prefix);

// (std::string s, std::string_view from, std::string_view to)
// returns S with every occurrence of FROM replaced by TO
std::string replace_all(std::string s, std::string_view from, std::string_view to);

// (std::string_view s)
// returns S quoted for /bin/sh: 'it'\''s' style single quoting
std::string shell_quote(std::string_view s);

// (std::string_view name)
// turns a free-form project name into a safe identifier for file names and
// make targets: lowercase, [a-z0-9_-] only, never empty ("My App!" -> "my-app")
std::string slugify(std::string_view name);

// (std::vector<std::string>& v, const std::string& word)
// appends WORD to V unless it is already there; returns true if added
bool add_unique(std::vector<std::string>& v, const std::string& word);

// (std::vector<std::string>& v, const std::string& word)
// removes every WORD from V; returns true if something was removed
bool remove_word(std::vector<std::string>& v, const std::string& word);

// (const std::vector<std::string>& v, const std::string& word)
// true when V contains WORD
bool contains(const std::vector<std::string>& v, const std::string& word);

} // namespace pgui
