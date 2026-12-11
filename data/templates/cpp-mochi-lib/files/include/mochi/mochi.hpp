// mochi.hpp -- public C++ API of libmochi: draws Mochi, a small original
// round character, in the terminal.
//
// =====================================================================
//  WHAT IS A LIBRARY?
// =====================================================================
//  Compiled code that is meant to be USED by other programs instead of
//  being run on its own. It has two halves:
//
//   1. the INTERFACE: this header. It tells the compiler which functions
//      and types exist, so that code calling them compiles. It contains
//      no machine code (except inline functions/templates).
//   2. the IMPLEMENTATION: the compiled machine code of src/mochi.cpp,
//      packaged as a library file. The LINKER (or the dynamic loader)
//      connects the calls in your program with this code.
//
//  Kinds of libraries (all built by this project's Makefile):
//
//   * STATIC library   lib/libmochi.a
//       An archive (made with `ar`) of plain object files (.o). At link time
//       the linker COPIES the needed object files into your executable.
//       + the program is self-contained: nothing to install next to it
//       + no run-time lookup, marginally faster calls
//       - every program carries its own copy (disk and RAM)
//       - fixing a bug in the library means re-linking every program
//
//   * SHARED library   lib/libmochi.so.1.0.0   (".so" = shared object)
//       A real ELF file, compiled as position-independent code (-fPIC) so
//       that it can be loaded at any address. The executable only records
//       "I need libmochi.so.1" (its SONAME). When the program STARTS, the
//       dynamic loader (/lib64/ld-linux-x86-64.so.2) finds the file,
//       maps it into memory and resolves the symbols.
//       + one copy on disk and in RAM shared by every program using it
//       + update the .so and every program gets the fix without re-linking
//       - the .so must be findable at run time (see README: rpath,
//         LD_LIBRARY_PATH, ldconfig); otherwise: "cannot open shared
//         object file"
//       - changing the ABI (layout of classes, signatures) breaks old
//         programs: that is what the version number in the SONAME is for
//
//   * DYNAMICALLY LOADED (plugin)   same .so, opened with dlopen()
//       The program is NOT linked against the library at all. It decides
//       at RUN time which file to open, then looks functions up by name
//       with dlsym(). This is how plugins work. Since C++ names are
//       "mangled" (mochi::draw becomes _ZN5mochi4drawENS_4MoodEb), the
//       functions meant for dlsym are declared extern "C" (see mochi.h).
//
//   * HEADER-ONLY library   (not built here)
//       Everything is inline in headers (like much of the C++ standard
//       library or GLM). Nothing to link; compiled again in every .cpp.
//
//  Platform note: .a/.so, ELF, -fPIC and ld-linux are the Linux (and BSD)
//  names. Windows uses .lib/.dll, macOS .a/.dylib. This project targets
//  amd64 Linux (Debian, Gentoo).
// =====================================================================
#pragma once

#include <iosfwd>
#include <string>

// Symbol visibility: the library is compiled with -fvisibility=hidden, so
// only what is marked MOCHI_API (visibility "default") is exported from the .so. Smaller symbol
// table, faster loading, and internal helpers cannot be used by mistake.

#ifndef MOCHI_API
#define MOCHI_API __attribute__((visibility("default")))
#endif

namespace mochi {

// Which face Mochi makes.
enum class Mood { happy, sleepy, surprised, love };

// (Mood mood, bool color)
// returns the drawing as a string, one line per row; with COLOR the
// string contains ANSI escape codes (green sprout, pink cheeks)
MOCHI_API std::string render(Mood mood, bool color = true);

// (std::ostream& out, Mood mood, bool color)
// writes render(mood, color) to OUT
MOCHI_API void draw(std::ostream& out, Mood mood = Mood::happy, bool color = true);

// (const std::string& name, Mood& out)
// parses "happy", "sleepy", "surprised" or "love"; returns false if unknown
MOCHI_API bool parse_mood(const std::string& name, Mood& out);

// version of the library, e.g. "1.0.0" (compiled INTO the library, so it
// shows which .so was really loaded, not which header you compiled with)
MOCHI_API const char* version();

}  // namespace mochi
