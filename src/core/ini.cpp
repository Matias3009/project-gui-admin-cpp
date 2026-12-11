// ini.cpp -- implementation of the ordered INI reader/writer.
#include "core/ini.hpp"

#include "core/strings.hpp"

#include <fstream>
#include <sstream>

namespace pgui {

namespace fs = std::filesystem;

std::optional<std::string> IniSection::find(const std::string& key) const
{
    for (const auto& [k, v] : entries)
        if (k == key) return v;
    return std::nullopt;
}

void IniSection::set(const std::string& key, const std::string& value)
{
    for (auto& [k, v] : entries) {
        if (k == key) {
            v = value;
            return;
        }
    }
    entries.emplace_back(key, value);
}

Ini Ini::parse(const std::string& text)
{
    Ini ini;
    std::istringstream in(text);
    std::string line;
    IniSection* current = &ini.section_or_add("");
    int number = 0;
    while (std::getline(in, line)) {
        ++number;
        std::string t = trim(line);
        if (t.empty() || t[0] == '#' || t[0] == ';') continue;
        if (t.front() == '[') {
            if (t.back() != ']') {
                ini.errors_.push_back("line " + std::to_string(number) + ": " + t);
                continue;
            }
            current = &ini.section_or_add(trim(t.substr(1, t.size() - 2)));
            continue;
        }
        auto eq = t.find('=');
        if (eq == std::string::npos) {
            ini.errors_.push_back("line " + std::to_string(number) + ": " + t);
            continue;
        }
        current->set(trim(t.substr(0, eq)), trim(t.substr(eq + 1)));
    }
    return ini;
}

std::optional<Ini> Ini::load(const fs::path& file)
{
    auto text = read_file(file);
    if (!text) return std::nullopt;
    return parse(*text);
}

std::string Ini::to_string() const
{
    std::string out;
    for (const auto& sec : sections_) {
        if (sec.name.empty() && sec.entries.empty()) continue;
        if (!sec.name.empty()) {
            if (!out.empty()) out += '\n';
            out += "[" + sec.name + "]\n";
        }
        for (const auto& [k, v] : sec.entries) {
            out += k;
            out += v.empty() ? " =" : " = ";
            out += v;
            out += '\n';
        }
    }
    return out;
}

bool Ini::save(const fs::path& file) const { return write_file(file, to_string()); }

std::string Ini::get(const std::string& section, const std::string& key,
                     const std::string& def) const
{
    if (const IniSection* s = this->section(section))
        if (auto v = s->find(key)) return *v;
    return def;
}

bool Ini::get_bool(const std::string& section, const std::string& key, bool def) const
{
    std::string v = get(section, key);
    if (v == "true" || v == "yes" || v == "on" || v == "1") return true;
    if (v == "false" || v == "no" || v == "off" || v == "0") return false;
    return def;
}

bool Ini::has(const std::string& section, const std::string& key) const
{
    const IniSection* s = this->section(section);
    return s && s->find(key).has_value();
}

void Ini::set(const std::string& section, const std::string& key, const std::string& value)
{
    section_or_add(section).set(key, value);
}

const IniSection* Ini::section(const std::string& name) const
{
    for (const auto& s : sections_)
        if (s.name == name) return &s;
    return nullptr;
}

IniSection& Ini::section_or_add(const std::string& name)
{
    for (auto& s : sections_)
        if (s.name == name) return s;
    sections_.push_back(IniSection{name, {}});
    return sections_.back();
}

std::optional<std::string> read_file(const fs::path& file)
{
    std::ifstream in(file, std::ios::binary);
    if (!in) return std::nullopt;
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

bool write_file(const fs::path& file, const std::string& text)
{
    std::error_code ec;
    if (file.has_parent_path()) fs::create_directories(file.parent_path(), ec);
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out << text;
    return static_cast<bool>(out);
}

} // namespace pgui
