// mochi.cpp -- implementation of libmochi (C++ API and C API).
//
// This one file is compiled TWICE by the Makefile:
//   build/static/mochi.o   normal code        -> archived into libmochi.a
//   build/shared/mochi.o   -fPIC (position-   -> linked into libmochi.so
//                          independent code)
// Position-independent code reaches its global data through a table (the
// GOT) instead of fixed addresses, so the loader can put the .so anywhere
// in memory, and the same physical pages can be shared by every process.
#define MOCHI_BUILDING   // turn MOCHI_API into "export this symbol"
#include "mochi/mochi.h"
#include "mochi/mochi.hpp"

#include <array>
#include <iostream>
#include <sstream>

#ifndef MOCHI_VERSION
#define MOCHI_VERSION "unknown"   // the Makefile passes -DMOCHI_VERSION=...
#endif

namespace {   // anonymous namespace = internal linkage: never exported

// ANSI escape sequences ("\033[" = ESC [): colors for terminals.
constexpr const char* RESET = "\033[0m";
constexpr const char* GREEN = "\033[32m";
constexpr const char* PINK = "\033[95m";
constexpr const char* DARK = "\033[1;30m";
constexpr const char* WHITE = "\033[97m";

// The parts of the face that change with the mood.
struct Face {
    const char* above;   // what floats above the sprout ("z Z", hearts)
    const char* eyes;    // exactly 9 characters: left eye ... right eye
    const char* mouth;   // exactly 3 characters
};

// (mochi::Mood mood)
// returns the face parts for MOOD
Face face_for(mochi::Mood mood)
{
    switch (mood) {
    case mochi::Mood::sleepy:    return {"   z Z  ", "-       -", " o "};
    case mochi::Mood::surprised: return {"   !    ", "O       O", " o "};
    case mochi::Mood::love:      return {"  <3 <3 ", "@       @", " w "};
    case mochi::Mood::happy:
    default:                     return {"        ", "^       ^", " w "};
    }
}

// (const char* code, const std::string& text, bool color)
// wraps TEXT in a color code when COLOR is true
std::string paint(const char* code, const std::string& text, bool color)
{
    return color ? std::string(code) + text + RESET : text;
}

}  // namespace

// (Mood mood, bool color)
// builds the drawing line by line; ANSI colors when COLOR is true
std::string mochi::render(Mood mood, bool color)
{
    // Mochi: a round rice-cake creature with a leaf sprout, pink cheeks and
    // two tiny feet. Every line is built from colored pieces.
    const Face f = face_for(mood);
    const auto g = [&](const std::string& s) { return paint(GREEN, s, color); };
    const auto w = [&](const std::string& s) { return paint(WHITE, s, color); };
    const auto p = [&](const std::string& s) { return paint(PINK, s, color); };
    const auto d = [&](const std::string& s) { return paint(DARK, s, color); };

    std::ostringstream o;
    o << "        " << p(f.above) << '\n'
      << "          " << g("\\ /") << '\n'
      << "           " << g("|") << '\n'
      << "      " << w(".-''''''''-.") << '\n'
      << "    " << w(".'            '.") << '\n'
      << "   " << w("/   ") << d(f.eyes) << w("    \\") << '\n'
      << "  " << w("|  ") << p("(\")") << w("  ") << d(f.mouth) << w("  ") << p("(\")") << w("   |") << '\n'
      << "   " << w("\\                /") << '\n'
      << "    " << w("'-.__________.-'") << '\n'
      << "      " << w("(__)") << "    " << w("(__)") << '\n';
    return o.str();
}

// (std::ostream& out, Mood mood, bool color)
// writes render(mood, color) to OUT
void mochi::draw(std::ostream& out, Mood mood, bool color)
{
    out << render(mood, color);
}

// (const std::string& name, Mood& out)
// "happy", "sleepy", "surprised" or "love" -> OUT; false if unknown
bool mochi::parse_mood(const std::string& name, Mood& out)
{
    static constexpr std::array<std::pair<const char*, Mood>, 4> names{{
        {"happy", Mood::happy}, {"sleepy", Mood::sleepy},
        {"surprised", Mood::surprised}, {"love", Mood::love},
    }};
    for (const auto& [n, m] : names)
        if (name == n) {
            out = m;
            return true;
        }
    return false;
}

// the version compiled into the library (MOCHI_VERSION from the Makefile)
const char* mochi::version()
{
    return MOCHI_VERSION;
}

// ---- C API: thin wrappers with C linkage (declared in mochi.h) ----------

// (int mood, int use_color)
// C entry point for dlsym / other languages; -1 for an unknown mood
extern "C" int mochi_draw(int mood, int use_color)
{
    if (mood < 0 || mood > 3)
        return -1;
    mochi::draw(std::cout, static_cast<mochi::Mood>(mood), use_color != 0);
    std::cout.flush();
    return 0;
}

// C entry point returning the version string
extern "C" const char* mochi_version(void)
{
    return MOCHI_VERSION;
}
