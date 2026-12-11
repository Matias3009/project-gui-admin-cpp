// main.cpp -- command line: {{TARGET}} [--top N] [FILE...]
//
// Prints lines, words and characters of each FILE (or of standard input),
// a total when there are several files, and with --top N the N most
// frequent words.
#include "text_stats.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

void usage()
{
    std::cerr << "usage: {{TARGET}} [--top N] [FILE...]\n";
}

void print(const TextStats& s, const std::string& name)
{
    std::printf("%8zu %8zu %8zu %s\n", s.lines, s.words, s.chars, name.c_str());
}

} // namespace

int main(int argc, char** argv)
{
    std::size_t top = 0;
    std::vector<std::string> files;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "-h" || a == "--help") {
            usage();
            return 0;
        }
        if (a == "--top" && i + 1 < argc) top = std::stoul(argv[++i]);
        else files.push_back(a);
    }

    TextStats total;
    int status = 0;
    if (files.empty()) {
        total = count_stream(std::cin);
        print(total, "-");
    }
    for (const auto& f : files) {
        std::ifstream in(f, std::ios::binary);
        if (!in) {
            std::cerr << "{{TARGET}}: cannot open " << f << "\n";
            status = 1;
            continue;
        }
        TextStats s = count_stream(in);
        print(s, f);
        total += s;
    }
    if (files.size() > 1) print(total, "total");

    if (top) {
        std::vector<std::pair<std::string, std::size_t>> words(total.frequency.begin(),
                                                               total.frequency.end());
        std::sort(words.begin(), words.end(),
                  [](const auto& a, const auto& b) { return a.second > b.second; });
        for (std::size_t i = 0; i < top && i < words.size(); ++i)
            std::printf("%8zu %s\n", words[i].second, words[i].first.c_str());
    }
    return status;
}
