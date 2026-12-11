// process.cpp -- popen-based synchronous command execution.
#include "core/process.hpp"

#include "core/strings.hpp"

#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <cstdio>
#include <cstdlib>

namespace pgui {

namespace fs = std::filesystem;

ProcessResult run_command(const std::string& command, const fs::path& cwd)
{
    std::string full = "exec 2>&1 </dev/null; ";
    if (!cwd.empty()) full += "cd " + shell_quote(cwd.string()) + " || exit 127; ";
    full += command;

    ProcessResult result;
    FILE* pipe = popen(full.c_str(), "r");
    if (!pipe) return result;
    std::array<char, 4096> buf{};
    std::size_t n;
    while ((n = std::fread(buf.data(), 1, buf.size(), pipe)) > 0)
        result.output.append(buf.data(), n);
    int raw = pclose(pipe);
    if (raw == -1) result.status = -1;
    else if (WIFEXITED(raw)) result.status = WEXITSTATUS(raw);
    else result.status = 128 + (WIFSIGNALED(raw) ? WTERMSIG(raw) : 0);
    return result;
}

std::optional<fs::path> find_executable(const std::string& program)
{
    if (program.empty()) return std::nullopt;
    if (program.find('/') != std::string::npos) {
        if (access(program.c_str(), X_OK) == 0) return fs::path(program);
        return std::nullopt;
    }
    for (const std::string& dir : split(env_or_empty("PATH"), ':')) {
        if (dir.empty()) continue;
        fs::path candidate = fs::path(dir) / program;
        if (access(candidate.c_str(), X_OK) == 0) return candidate;
    }
    return std::nullopt;
}

std::string env_or_empty(const std::string& name)
{
    const char* v = std::getenv(name.c_str());
    return v ? std::string(v) : std::string();
}

} // namespace pgui
