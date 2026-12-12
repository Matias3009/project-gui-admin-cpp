// page_git.cpp -- the Git tab: status, commit, branches, remotes, log.
#include "core/git.hpp"
#include "core/strings.hpp"
#include "gui/command_runner.hpp"
#include "gui/pages.hpp"
#include "gui/popups.hpp"
#include "gui/widgets.hpp"

#include <imgui.h>
#include <imgui_stdlib.h>

#include <cfloat>

namespace pgui {

namespace {

// human words for the two porcelain status letters
std::string describe(const std::string& code)
{
    if (code == "??") return "untracked";
    if (code == "!!") return "ignored";
    std::string out;
    auto word = [](char c) -> const char* {
        switch (c) {
        case 'M': return "modified";
        case 'A': return "added";
        case 'D': return "deleted";
        case 'R': return "renamed";
        case 'C': return "copied";
        case 'U': return "conflict";
        default: return nullptr;
        }
    };
    if (code.size() > 0)
        if (const char* w = word(code[0])) out += std::string("staged ") + w;
    if (code.size() > 1)
        if (const char* w = word(code[1])) out += (out.empty() ? "" : ", ") + std::string(w);
    return out;
}

} // namespace

void GitPage::load() { refresh(); }

void GitPage::run_git(const std::string& title, const std::string& command)
{
    // GIT_TERMINAL_PROMPT=0: fail instead of waiting for a password on stdin
    ctx_.runner->run(title, "GIT_TERMINAL_PROMPT=0 " + command, ctx_.project.root, [this](int) { refresh(); });
}

void GitPage::refresh()
{
    status_.clear();
    log_.clear();
    branches_.clear();
    remotes_.clear();
    if (!ctx_.has_project()) return;
    const auto& root = ctx_.project.root;
    repo_ = git::is_repo(root);
    if (!repo_) {
        state_ = "Not a git repository. `git init` creates one (the .gitignore is already prepared by project-gui).";
        return;
    }
    status_ = git::status(root);
    std::string branch = git::current_branch(root);
    state_ = "On branch " + (branch.empty() ? std::string("(detached)") : branch) + " - " +
             std::to_string(status_.size()) + " changed file(s)";
    branches_ = git::branches(root);
    branch_ = branch;
    remotes_ = git::remotes(root);
    log_ = git::log(root, 50);
    if (log_.empty()) log_.push_back("(no commits yet)");
}

void GitPage::draw()
{
    // one column that scrolls vertically: status, changes + commit, branch,
    // remote, history
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(state_.c_str());
    ui::ButtonRow top;
    if (!repo_ && top.button("git init")) run_git("git init", "git init");
    if (top.button("Refresh")) refresh();

    ui::section("Changes");
    if (ImGui::BeginTable("status", 2,
                          ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersOuter | ImGuiTableFlags_ScrollY |
                              ImGuiTableFlags_Resizable,
                          ImVec2(0, ImGui::GetTextLineHeightWithSpacing() * 8))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("State", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 9);
        ImGui::TableSetupColumn("File", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();
        for (const auto& e : status_) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted(describe(e.code).c_str());
            ImGui::TableSetColumnIndex(1);
            ImGui::TextUnformatted(e.path.c_str());
        }
        ImGui::EndTable();
    }
    ImGui::InputTextMultiline("##message", &message_, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 3.5f));
    if (message_.empty()) {
        // a hint inside the empty field
        ImVec2 p = ImGui::GetItemRectMin();
        ImGui::GetWindowDrawList()->AddText(
            ImVec2(p.x + ImGui::GetStyle().FramePadding.x, p.y + ImGui::GetStyle().FramePadding.y),
            ImGui::GetColorU32(ImGuiCol_TextDisabled), "Commit message");
    }
    ui::ButtonRow crow;
    if (crow.button("Stage all & commit", nullptr, repo_)) {
        std::string msg = trim(message_);
        if (msg.empty()) {
            ui::message("Commit", "Write a commit message first.");
        } else {
            if (ctx_.dirty()) ctx_.apply(); // commit the saved settings, not stale ones
            run_git("git commit", git::commit_all_command(msg));
            message_.clear();
        }
    }
    if (crow.button("Show diff", nullptr, repo_))
        run_git("git diff", "git --no-pager diff --stat && git --no-pager diff");

    ui::section("Branch");
    float sw = ImGui::CalcTextSize("Switch / create").x + ImGui::GetStyle().FramePadding.x * 2;
    ImGui::BeginGroup();
    ImGui::PushItemWidth(std::max(80.0f, ImGui::GetContentRegionAvail().x - sw - ImGui::GetStyle().ItemSpacing.x));
    ImGui::BeginChild("branch_field", ImVec2(ImGui::CalcItemWidth(), ImGui::GetFrameHeight()), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar);
    ui::combo_input("branch", branch_, branches_);
    ImGui::EndChild();
    ImGui::PopItemWidth();
    ImGui::EndGroup();
    ui::tip("pick a branch or type a new name");
    ImGui::SameLine();
    if (ImGui::Button("Switch / create")) {
        std::string b = trim(branch_);
        if (!b.empty()) run_git("git switch " + b, git::switch_branch_command(b));
    }

    ui::section("Remote");
    ui::text_wrapped(remotes_.empty() ? std::string(repo_ ? "no remotes" : "") : join(remotes_, "\n"));
    if (ui::begin_form("remote")) {
        ui::label("Name");
        ui::input("##remote_name", remote_name_);
        ui::label("URL");
        ui::input("##remote_url", remote_url_, "git@host:user/repo.git");
        ui::end_form();
    }
    ui::ButtonRow prow;
    if (prow.button("Set remote", nullptr, repo_)) {
        std::string name = trim(remote_name_), url = trim(remote_url_);
        if (!name.empty() && !url.empty()) run_git("git remote", git::set_remote_command(name, url));
    }
    if (prow.button("Push", nullptr, repo_)) {
        std::string name = trim(remote_name_);
        run_git("git push", "git push -u " + shell_quote(name.empty() ? "origin" : name) + " HEAD");
    }
    if (prow.button("Pull (fast-forward)", nullptr, repo_)) run_git("git pull", "git pull --ff-only");
    if (prow.button("Fetch", nullptr, repo_)) run_git("git fetch", "git fetch --all --prune");

    ui::section("History (last 50)");
    ImGui::BeginChild("history", ImVec2(0, std::max(ImGui::GetTextLineHeightWithSpacing() * 8,
                                                    ImGui::GetContentRegionAvail().y)),
                      ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
    ImGui::PushFont(ui::fonts().mono, 0.0f);
    for (const auto& l : log_) ImGui::TextUnformatted(l.c_str());
    ImGui::PopFont();
    ImGui::EndChild();
}

} // namespace pgui
