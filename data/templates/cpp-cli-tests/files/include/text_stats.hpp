// text_stats.hpp -- counting lines, words and characters (the logic of the tool).
//
// The logic lives here, apart from main.cpp, so that tests/ can link it
// without main(): the generated `make test` links every tests/*.cpp with all
// objects of src/ EXCEPT src/main.*.
#pragma once

#include <cstddef>
#include <istream>
#include <map>
#include <string>
#include <string_view>

// Counts gathered from one text.
struct TextStats {
    std::size_t lines = 0;
    std::size_t words = 0;
    std::size_t chars = 0;
    // how many times each lowercase word appears
    std::map<std::string, std::size_t> frequency;

    // (const TextStats& other) adds OTHER's counts to these
    TextStats& operator+=(const TextStats& other);
};

// (std::string_view text)
// counts TEXT: lines are '\n'-terminated (a last line without '\n' counts),
// words are runs of letters, digits, '_' and '\''
TextStats count_text(std::string_view text);

// (std::istream& in)
// reads IN to the end and counts it
TextStats count_stream(std::istream& in);
