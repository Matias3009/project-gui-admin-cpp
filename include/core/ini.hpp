// ini.hpp -- a tiny ordered INI reader/writer.
//
// Every data file of project-gui is INI so a human can read, edit and diff
// it: project.pgui (a project's manifest), data/libraries.ini (the library
// catalog), data/templates/*/template.ini and the user settings.
//
//   # comment            ; comment
//   [section]
//   key = value          values are raw text up to the end of the line
//   list = a b c         lists are space-separated words (see split_words)
//
// Sections and keys keep the order in which they were read or set, so a file
// that is loaded and saved again does not get shuffled. Comments are not
// preserved on save: files the user edits by hand (the main Makefile) are
// never rewritten by project-gui, only the manifest is.
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace pgui {

// One [section] with its key = value lines, in file order.
struct IniSection {
    // the text between [ and ], e.g. "project" or "library.mylib"
    std::string name;

    // key/value pairs in the order they appear
    std::vector<std::pair<std::string, std::string>> entries;

    // (const std::string& key)
    // the value of KEY, or nullopt when the key is absent
    std::optional<std::string> find(const std::string& key) const;

    // (const std::string& key, const std::string& value)
    // sets KEY to VALUE, appending the key if it is new
    void set(const std::string& key, const std::string& value);
};

// An ordered collection of sections; the "" section holds keys that appear
// before the first [header].
class Ini {
public:
    // (const std::string& text)
    // parses TEXT; malformed lines are ignored (they are reported by errors())
    static Ini parse(const std::string& text);

    // (const std::filesystem::path& file)
    // reads and parses FILE; nullopt if the file cannot be read
    static std::optional<Ini> load(const std::filesystem::path& file);

    // serializes back to INI text
    std::string to_string() const;

    // (const std::filesystem::path& file)
    // writes to_string() to FILE; returns false on I/O error
    bool save(const std::filesystem::path& file) const;

    // (const std::string& section, const std::string& key, const std::string& def = "")
    // the value of SECTION.KEY, or DEF when absent
    std::string get(const std::string& section, const std::string& key,
                    const std::string& def = "") const;

    // (const std::string& section, const std::string& key, bool def)
    // a boolean value: true/yes/on/1 are true, false/no/off/0 are false
    bool get_bool(const std::string& section, const std::string& key, bool def) const;

    // (const std::string& section, const std::string& key)
    // true when SECTION has KEY
    bool has(const std::string& section, const std::string& key) const;

    // (const std::string& section, const std::string& key, const std::string& value)
    // sets SECTION.KEY, creating the section when needed
    void set(const std::string& section, const std::string& key, const std::string& value);

    // (const std::string& name)
    // the section called NAME, or nullptr
    const IniSection* section(const std::string& name) const;

    // (const std::string& name)
    // the section called NAME, created empty at the end if missing
    IniSection& section_or_add(const std::string& name);

    // every section in file order
    const std::vector<IniSection>& sections() const { return sections_; }

    // the lines that could not be parsed, as "line N: text"
    const std::vector<std::string>& errors() const { return errors_; }

private:
    // sections in order of appearance
    std::vector<IniSection> sections_;

    // parse problems collected by parse()
    std::vector<std::string> errors_;
};

// (const std::filesystem::path& file)
// reads a whole text file; nullopt when it cannot be opened
std::optional<std::string> read_file(const std::filesystem::path& file);

// (const std::filesystem::path& file, const std::string& text)
// writes TEXT to FILE (creating parent directories); false on error
bool write_file(const std::filesystem::path& file, const std::string& text);

} // namespace pgui
