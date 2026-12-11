// text_stats.cpp -- implementation of the counters.
#include "text_stats.hpp"

#include <cctype>
#include <iterator>

TextStats& TextStats::operator+=(const TextStats& o)
{
    lines += o.lines;
    words += o.words;
    chars += o.chars;
    for (const auto& [w, n] : o.frequency) frequency[w] += n;
    return *this;
}

namespace {
bool is_word_char(char c)
{
    auto u = static_cast<unsigned char>(c);
    return std::isalnum(u) || c == '_' || c == '\'';
}
} // namespace

TextStats count_text(std::string_view text)
{
    TextStats s;
    s.chars = text.size();
    std::string word;
    for (char c : text) {
        if (c == '\n') ++s.lines;
        if (is_word_char(c)) {
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        } else if (!word.empty()) {
            ++s.words;
            ++s.frequency[word];
            word.clear();
        }
    }
    if (!word.empty()) {
        ++s.words;
        ++s.frequency[word];
    }
    if (!text.empty() && text.back() != '\n') ++s.lines;
    return s;
}

TextStats count_stream(std::istream& in)
{
    std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    return count_text(text);
}
