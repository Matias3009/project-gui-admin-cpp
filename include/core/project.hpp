// project.hpp -- a managed project and its manifest, project.pgui.
//
// project.pgui sits at the root of every project that project-gui manages.
// It is the single source of truth for the generated build files
// (.pgui/config.mk and .pgui/rules.mk). It is plain INI, so it can be read,
// diffed and edited by hand:
//
//   [project]   name, version, description, template it came from
//   [build]     language, toolchain (gcc/clang), kind, standard, flags
//   [dirs]      src, include, build, bin, lib, examples, tests, extra dirs
//   [libraries] use = sdl3 opengl imgui ...   (ids from the library catalog)
//   [library.X] a project-local library definition (custom pkg-config name,
//               raw flags or a vendored git repo; same keys as libraries.ini)
//   [debug] [profile] [analysis]   settings of the future tool modules
//
// Sections and keys project-gui does not know are kept when the manifest is
// saved, so future modules (or the user) can store their own settings.
#pragma once

#include "core/ini.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace pgui {

// the manifest file name, at the project root
inline constexpr const char* kManifestName = "project.pgui";

// the directory of generated files, at the project root
inline constexpr const char* kGeneratedDir = ".pgui";

// Source language: decides the default compiler driver and file extensions.
enum class Language { C, Cxx };

// Compiler family: gcc -> gcc/g++, clang -> clang/clang++.
enum class Toolchain { Gcc, Clang };

// What the project builds.
enum class TargetKind {
    Executable, // bin/<target>
    StaticLib,  // lib/lib<target>.a
    SharedLib,  // lib/lib<target>.so.<version> (+ soname and linker-name links)
    Library     // both the static and the shared library
};

// (Language l) "c" or "c++"
const char* to_string(Language l);
// (Toolchain t) "gcc" or "clang"
const char* to_string(Toolchain t);
// (TargetKind k) "executable", "static", "shared" or "library"
const char* to_string(TargetKind k);

// (const std::string& s) parses "c"/"c++" (anything else is c++)
Language language_from(const std::string& s);
// (const std::string& s) parses "gcc"/"clang" (anything else is gcc)
Toolchain toolchain_from(const std::string& s);
// (const std::string& s) parses a TargetKind name (anything else is executable)
TargetKind kind_from(const std::string& s);

// All settings of one project, mirrored from and to project.pgui.
struct Project {
    // absolute path of the project directory (not stored in the manifest)
    std::filesystem::path root;

    // --- [project] ---
    // display name, e.g. "My Game"
    std::string name = "project";
    // version, used for the shared-library real name (libX.so.1.2.3)
    std::string version = "0.1.0";
    // one-line description shown in the GUI and the README
    std::string description;
    // id of the template the project was created from ("" = blank)
    std::string template_id;

    // --- [build] ---
    Language language = Language::Cxx;
    Toolchain toolchain = Toolchain::Gcc;
    TargetKind kind = TargetKind::Executable;
    // output name without prefix/suffix: bin/<target> or lib/lib<target>.a
    std::string target = "project";
    // -std= value for C files
    std::string c_std = "c17";
    // -std= value for C++ files
    std::string cxx_std = "c++20";
    // warning flags for the project's own sources (not for vendored code)
    std::string warnings = "-Wall -Wextra -Wpedantic -Wshadow";
    // optimization/debug-info flags of the normal build
    std::string optimize = "-O2 -g";
    // optimization flags of `make debug`
    std::string debug_optimize = "-O0 -g3";
    // -fsanitize= list of `make debug` ("" = no sanitizers)
    std::string sanitizers = "address,undefined";
    // flags of `make profile` (frame pointers keep perf call stacks usable)
    std::string profile_optimize = "-O2 -g -fno-omit-frame-pointer";
    // preprocessor definitions, written without -D: "FOO BAR=2"
    std::string defines;
    // extra flags appended to the generated variables
    std::string cppflags, cflags, cxxflags, ldflags, ldlibs;
    // arguments passed to the program by `make run`
    std::string run_args;

    // --- [dirs] ---
    std::string src_dir = "src";
    // public headers; added with -I
    std::string include_dir = "include";
    std::string build_dir = "build";
    std::string bin_dir = "bin";
    std::string lib_dir = "lib";
    // for library projects: every file here becomes a program linked with the library
    std::string examples_dir;
    std::string tests_dir = "tests";
    // more directories to create and keep (docs, assets, third_party...)
    std::vector<std::string> extra_dirs;
    // more -I directories besides include_dir
    std::vector<std::string> include_dirs;

    // --- [libraries] ---
    // catalog (or [library.X]) ids the project uses, in order
    std::vector<std::string> libraries;

    // the whole manifest as read, so unknown sections survive a save
    Ini raw;

    // (const std::filesystem::path& root)
    // reads ROOT/project.pgui; throws std::runtime_error when missing or broken
    static Project load(const std::filesystem::path& root);

    // (const std::filesystem::path& dir)
    // true when DIR contains a project.pgui
    static bool is_project(const std::filesystem::path& dir);

    // writes root/project.pgui (keeps unknown sections from `raw`)
    void save();

    // the manifest as INI text (what save() writes)
    std::string to_ini_text();

    // "gcc"/"clang" depending on the toolchain
    std::string cc() const;
    // "g++"/"clang++" depending on the toolchain
    std::string cxx() const;

    // the main output path relative to root, e.g. "bin/hello" or "lib/libmochi.a"
    std::string output_path() const;

    // problems that make the settings unsafe or unusable, e.g. a build
    // directory of "." (make clean runs rm -rf on it); empty when valid
    std::vector<std::string> validate() const;

    // every directory the project should have (src, include, tests, extra...)
    std::vector<std::string> standard_dirs() const;

    // (const std::string& section, const std::string& key, const std::string& def = "")
    // a value from any section of the manifest, including ones project-gui
    // does not model (e.g. [debug] debugger = gdb)
    std::string extra(const std::string& section, const std::string& key,
                      const std::string& def = "") const;

    // (const std::string& section, const std::string& key, const std::string& value)
    // sets a value in any section; saved with the rest of the manifest
    void set_extra(const std::string& section, const std::string& key, const std::string& value);

private:
    // copies the modeled fields into `raw`
    void sync_to_raw();
};

} // namespace pgui
