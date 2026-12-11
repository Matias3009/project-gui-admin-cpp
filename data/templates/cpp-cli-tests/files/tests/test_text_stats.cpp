// test_text_stats.cpp -- unit tests for text_stats, run by `make test`.
//
// Each tests/*.cpp is its own program (bin/tests/<name>), linked with the
// project's objects except src/main.cpp. Exit status 0 = pass. For bigger
// suites, add the `doctest` or `gtest` library in project-gui.
#include "text_stats.hpp"

#include <iostream>
#include <sstream>

static int failures = 0;

#define CHECK(cond)                                                                      \
    do {                                                                                 \
        if (!(cond)) {                                                                   \
            std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK failed: " #cond "\n";   \
            ++failures;                                                                  \
        }                                                                                \
    } while (0)

int main()
{
    TextStats empty = count_text("");
    CHECK(empty.lines == 0 && empty.words == 0 && empty.chars == 0);

    TextStats s = count_text("Hello world\nhello again");
    CHECK(s.lines == 2);                 // the last line has no '\n' but counts
    CHECK(s.words == 4);
    CHECK(s.chars == 23);
    CHECK(s.frequency["hello"] == 2);    // case-insensitive

    CHECK(count_text("don't stop").words == 2);
    CHECK(count_text("a,b;;c").words == 3);

    std::istringstream in("one\ntwo\n");
    TextStats t = count_stream(in);
    t += s;
    CHECK(t.lines == 4 && t.words == 6);

    std::cout << "test_text_stats: " << (failures ? "FAILED" : "ok") << "\n";
    return failures ? 1 : 0;
}
