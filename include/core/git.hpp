// git.hpp -- the git queries the Git tab needs.
//
// Queries (status, branch, log) are synchronous and fast. Commands that
// change things (commit, push, checkout) are returned as shell strings so the
// GUI can run them asynchronously and show their output in the log panel.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace pgui::git {

// One line of `git status --porcelain`.
struct StatusEntry {
    // the two status letters, e.g. " M", "??", "A "
    std::string code;
    // path relative to the repository root
    std::string path;
};

// (const std::filesystem::path& root)
// true when ROOT is inside a git work tree
bool is_repo(const std::filesystem::path& root);

// (const std::filesystem::path& root)
// the current branch name ("" when detached or not a repo)
std::string current_branch(const std::filesystem::path& root);

// (const std::filesystem::path& root)
// every changed or untracked file
std::vector<StatusEntry> status(const std::filesystem::path& root);

// (const std::filesystem::path& root, int count)
// the last COUNT commits as "hash  date  subject" lines
std::vector<std::string> log(const std::filesystem::path& root, int count);

// (const std::filesystem::path& root)
// local branch names
std::vector<std::string> branches(const std::filesystem::path& root);

// (const std::filesystem::path& root)
// "name url" for every remote (fetch URLs)
std::vector<std::string> remotes(const std::filesystem::path& root);

// (const std::string& message)
// shell command: stage everything and commit with MESSAGE
std::string commit_all_command(const std::string& message);

// (const std::string& name, const std::string& url)
// shell command: add remote NAME, or change its URL when it exists
std::string set_remote_command(const std::string& name, const std::string& url);

// (const std::string& branch)
// shell command: switch to BRANCH, creating it when it does not exist
std::string switch_branch_command(const std::string& branch);

} // namespace pgui::git
