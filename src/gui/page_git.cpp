// page_git.cpp -- the Git tab: status, commit, branches, remotes, log.
#include "core/git.hpp"
#include "core/strings.hpp"
#include "gui/command_runner.hpp"
#include "gui/pages.hpp"
#include "gui/widgets.hpp"

#include <wx/button.h>
#include <wx/combobox.h>
#include <wx/listbox.h>
#include <wx/listctrl.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/wrapsizer.h>
#include <wx/statbox.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

namespace pgui {

namespace {

// human words for the two porcelain status letters
wxString describe(const std::string& code)
{
    if (code == "??") return "untracked";
    if (code == "!!") return "ignored";
    wxString out;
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
    if (const char* w = word(code[0])) out += wxString("staged ") + w;
    if (const char* w = word(code[1])) out += (out.empty() ? "" : ", ") + wxString(w);
    return out;
}

} // namespace

GitPage::GitPage(wxWindow* parent, ProjectContext& ctx) : ProjectPage(parent, ctx)
{
    // one column that scrolls vertically: status, changes + commit, branch,
    // remote, history
    auto* scroll = vscrolled(this);
    state_ = new wxStaticText(scroll, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_END);
    state_->SetMinSize(wxSize(60, -1));
    init_ = new wxButton(scroll, wxID_ANY, "git init", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    auto* refresh_btn = new wxButton(scroll, wxID_REFRESH, "Refresh", wxDefaultPosition, wxDefaultSize,
                                     wxBU_EXACTFIT);
    auto* top = new wxBoxSizer(wxHORIZONTAL);
    top->Add(state_, 1, wxALIGN_CENTER_VERTICAL);
    top->Add(init_, 0, wxRIGHT, 4);
    top->Add(refresh_btn, 0);

    auto* cbox = section(scroll, "Changes");
    wxWindow* cb = cbox->GetStaticBox();
    status_ = new wxListCtrl(cb, wxID_ANY, wxDefaultPosition, wxSize(80, 150), wxLC_REPORT);
    status_->AppendColumn("State", wxLIST_FORMAT_LEFT, 120);
    status_->AppendColumn("File", wxLIST_FORMAT_LEFT, 420);
    message_ = new wxTextCtrl(cb, wxID_ANY, "", wxDefaultPosition, wxSize(80, 56), wxTE_MULTILINE);
    message_->SetHint("Commit message");
    commit_ = new wxButton(cb, wxID_ANY, "Stage all && commit");
    auto* diff = new wxButton(cb, wxID_ANY, "Show diff");
    auto* crow = button_row();
    crow->Add(commit_, 0, wxRIGHT | wxBOTTOM, 4);
    crow->Add(diff, 0, wxBOTTOM, 4);
    cbox->Add(status_, 0, wxEXPAND | wxALL, 4);
    cbox->Add(message_, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);
    cbox->Add(crow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 4);

    auto* bbox = section(scroll, "Branch");
    wxWindow* bb = bbox->GetStaticBox();
    branch_ = new wxComboBox(bb, wxID_ANY);
    branch_->SetToolTip("pick a branch or type a new name");
    branch_->SetMinSize(wxSize(80, -1));
    auto* sw = new wxButton(bb, wxID_ANY, "Switch / create", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    auto* brow = new wxBoxSizer(wxHORIZONTAL);
    brow->Add(branch_, 1, wxRIGHT, 4);
    brow->Add(sw, 0);
    bbox->Add(brow, 0, wxEXPAND | wxALL, 4);

    auto* rbox = section(scroll, "Remote");
    wxWindow* rb = rbox->GetStaticBox();
    remotes_ = new wxStaticText(rb, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_END);
    remotes_->SetMinSize(wxSize(60, -1));
    remote_name_ = new wxTextCtrl(rb, wxID_ANY, "origin");
    remote_url_ = new wxTextCtrl(rb, wxID_ANY);
    remote_url_->SetHint("git@host:user/repo.git");
    auto* set_remote = new wxButton(rb, wxID_ANY, "Set remote");
    auto* rgrid = form_grid();
    add_field(rgrid, rb, "Name", remote_name_);
    add_field(rgrid, rb, "URL", remote_url_);
    auto* push = new wxButton(rb, wxID_ANY, "Push");
    auto* pull = new wxButton(rb, wxID_ANY, "Pull (fast-forward)");
    auto* fetch = new wxButton(rb, wxID_ANY, "Fetch");
    auto* prow = button_row();
    for (wxButton* b : {set_remote, push, pull, fetch}) prow->Add(b, 0, wxRIGHT | wxBOTTOM, 4);
    rbox->Add(remotes_, 0, wxEXPAND | wxALL, 4);
    rbox->Add(rgrid, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
    rbox->Add(prow, 0, wxEXPAND | wxLEFT | wxRIGHT, 4);

    auto* lbox = section(scroll, "History (last 50)");
    wxWindow* lb = lbox->GetStaticBox();
    log_ = new wxListBox(lb, wxID_ANY, wxDefaultPosition, wxSize(80, 160), 0, nullptr, wxLB_HSCROLL);
    log_->SetFont(wxFont(wxFontInfo(9).Family(wxFONTFAMILY_TELETYPE)));
    lbox->Add(log_, 0, wxEXPAND | wxALL, 4);

    auto* col = new wxBoxSizer(wxVERTICAL);
    col->Add(top, 0, wxEXPAND | wxALL, 6);
    for (wxSizer* box : {static_cast<wxSizer*>(cbox), static_cast<wxSizer*>(bbox), static_cast<wxSizer*>(rbox),
                         static_cast<wxSizer*>(lbox)})
        col->Add(box, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);
    scroll->SetSizer(col);
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(scroll, 1, wxEXPAND);
    SetSizer(sizer);

    refresh_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { refresh(); });
    init_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { run_git("git init", "git init"); });
    commit_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        std::string msg = trim(message_->GetValue().utf8_string());
        if (msg.empty()) {
            wxMessageBox("Write a commit message first.", "Commit", wxICON_INFORMATION, this);
            return;
        }
        if (ctx_.dirty()) ctx_.apply(); // commit the saved settings, not stale ones
        run_git("git commit", git::commit_all_command(msg));
        message_->Clear();
    });
    diff->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        run_git("git diff", "git --no-pager diff --stat && git --no-pager diff");
    });
    sw->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        std::string b = trim(branch_->GetValue().utf8_string());
        if (!b.empty()) run_git("git switch " + b, git::switch_branch_command(b));
    });
    set_remote->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        std::string name = trim(remote_name_->GetValue().utf8_string());
        std::string url = trim(remote_url_->GetValue().utf8_string());
        if (!name.empty() && !url.empty())
            run_git("git remote", git::set_remote_command(name, url));
    });
    push->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        std::string name = trim(remote_name_->GetValue().utf8_string());
        run_git("git push", "git push -u " + shell_quote(name.empty() ? "origin" : name) + " HEAD");
    });
    pull->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { run_git("git pull", "git pull --ff-only"); });
    fetch->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { run_git("git fetch", "git fetch --all --prune"); });
}

void GitPage::load() { refresh(); }

void GitPage::run_git(const std::string& title, const std::string& command)
{
    // GIT_TERMINAL_PROMPT=0: fail instead of waiting for a password on stdin
    ctx_.runner->run(title, "GIT_TERMINAL_PROMPT=0 " + command, ctx_.project.root,
                     [this](int) { refresh(); });
}

void GitPage::refresh()
{
    status_->DeleteAllItems();
    log_->Clear();
    branch_->Clear();
    if (!ctx_.has_project()) return;
    const auto& root = ctx_.project.root;
    bool repo = git::is_repo(root);
    init_->Show(!repo);
    commit_->Enable(repo);
    if (!repo) {
        state_->SetLabel("Not a git repository. `git init` creates one (the .gitignore is "
                         "already prepared by project-gui).");
        remotes_->SetLabel("");
        Layout();
        return;
    }
    auto entries = git::status(root);
    std::string branch = git::current_branch(root);
    state_->SetLabel(wxString::FromUTF8("On branch " + (branch.empty() ? "(detached)" : branch)) +
                     wxString::Format(" - %zu changed file(s)", entries.size()));
    for (const auto& e : entries) {
        long row = status_->InsertItem(status_->GetItemCount(), describe(e.code));
        status_->SetItem(row, 1, wxString::FromUTF8(e.path));
    }
    for (const auto& b : git::branches(root)) branch_->Append(wxString::FromUTF8(b));
    branch_->SetValue(wxString::FromUTF8(branch));
    auto remotes = git::remotes(root);
    remotes_->SetLabel(remotes.empty() ? wxString("no remotes")
                                       : wxString::FromUTF8(join(remotes, "\n")));
    for (const auto& l : git::log(root, 50)) log_->Append(wxString::FromUTF8(l));
    if (log_->IsEmpty()) log_->Append("(no commits yet)");
    Layout();
}

} // namespace pgui
