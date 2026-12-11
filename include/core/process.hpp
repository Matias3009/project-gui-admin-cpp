// process.hpp -- run short shell commands synchronously.
//
// Used for quick checks that must answer at once: "is pkg-config sdl3
// installed?", "what branch is this repo on?", "is gdb on PATH?". Long jobs
// (make, git clone, the user's program) are run asynchronously by the GUI's
// CommandRunner instead, so the window never freezes.
#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace pgui {

// What a finished command printed and how it ended.
struct ProcessResult {
    // exit status (0 = success); -1 if the command could not be started
    int status = -1;

    // standard output and standard error, interleaved (2>&1)
    std::string output;

    // true when status == 0
    bool ok() const { return status == 0; }
};

// (const std::string& command, const std::filesystem::path& cwd = {})
// runs COMMAND with /bin/sh -c in directory CWD (current directory when empty)
// and waits for it; stdin is /dev/null so the command can never block on input
ProcessResult run_command(const std::string& command, const std::filesystem::path& cwd = {});

// (const std::string& program)
// the full path of PROGRAM found in $PATH, or nullopt
std::optional<std::filesystem::path> find_executable(const std::string& program);

// (const std::string& name)
// the value of the environment variable NAME, or "" when unset
std::string env_or_empty(const std::string& name);

} // namespace pgui
