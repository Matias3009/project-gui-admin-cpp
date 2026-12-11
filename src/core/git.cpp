// git.cpp -- git queries through the git command line.
#include "core/git.hpp"

#include "core/process.hpp"
#include "core/strings.hpp"

#include <sstream>

namespace pgui::git {

namespace fs = std::filesystem;

namespace {
std::vector<std::string> lines_of(const std::string& text)
{
    std::vector<std::string> out;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line))
        if (!trim(line).empty()) out.push_back(line);
    return out;
}
} // namespace

bool is_repo(const fs::path& root)
{
    return run_command("git rev-parse --is-inside-work-tree", root).ok();
}

std::string current_branch(const fs::path& root)
{
    ProcessResult r = run_command("git symbolic-ref --short -q HEAD", root);
    return r.ok() ? trim(r.output) : std::string();
}

std::vector<StatusEntry> status(const fs::path& root)
{
    std::vector<StatusEntry> out;
    ProcessResult r = run_command("git status --porcelain=v1 --untracked-files=all", root);
    if (!r.ok()) return out;
    for (const auto& line : lines_of(r.output))
        if (line.size() > 3) out.push_back({line.substr(0, 2), line.substr(3)});
    return out;
}

std::vector<std::string> log(const fs::path& root, int count)
{
    ProcessResult r = run_command(
        "git log -n " + std::to_string(count) + " --date=short --format='%h  %ad  %s'", root);
    return r.ok() ? lines_of(r.output) : std::vector<std::string>{};
}

std::vector<std::string> branches(const fs::path& root)
{
    ProcessResult r = run_command("git branch --format='%(refname:short)'", root);
    return r.ok() ? lines_of(r.output) : std::vector<std::string>{};
}

std::vector<std::string> remotes(const fs::path& root)
{
    std::vector<std::string> out;
    ProcessResult r = run_command("git remote -v", root);
    if (!r.ok()) return out;
    for (const auto& line : lines_of(r.output)) {
        auto w = split_words(line);
        if (w.size() >= 3 && w[2] == "(fetch)") out.push_back(w[0] + " " + w[1]);
    }
    return out;
}

std::string commit_all_command(const std::string& message)
{
    return "git add -A && git commit -m " + shell_quote(message);
}

std::string set_remote_command(const std::string& name, const std::string& url)
{
    std::string n = shell_quote(name), u = shell_quote(url);
    return "git remote get-url " + n + " >/dev/null 2>&1 && git remote set-url " + n + " " + u +
           " || git remote add " + n + " " + u;
}

std::string switch_branch_command(const std::string& branch)
{
    std::string b = shell_quote(branch);
    return "git switch " + b + " 2>/dev/null || git switch -c " + b;
}

} // namespace pgui::git
