// command_runner.cpp -- asynchronous commands and the log panel.
#include "gui/command_runner.hpp"

#include "core/strings.hpp"

#include <wx/button.h>
#include <wx/panel.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/stream.h>
#include <wx/time.h>
#include <wx/utils.h>

namespace pgui {

namespace fs = std::filesystem;

// ---- LogPanel -------------------------------------------------------------

LogPanel::LogPanel(wxWindow* parent) : wxPanel(parent)
{
    auto* top = new wxBoxSizer(wxHORIZONTAL);
    status_ = new wxStaticText(this, wxID_ANY, "Output");
    stop_ = new wxButton(this, wxID_STOP, "Stop", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    auto* clear = new wxButton(this, wxID_CLEAR, "Clear", wxDefaultPosition, wxDefaultSize,
                               wxBU_EXACTFIT);
    auto* hide = new wxButton(this, wxID_ANY, "Hide", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    hide->SetToolTip("Hide the output panel (Ctrl+J shows it again)");
    stop_->Disable();
    top->Add(status_, 1, wxALIGN_CENTER_VERTICAL | wxLEFT, 4);
    top->Add(stop_, 0, wxRIGHT, 4);
    top->Add(clear, 0, wxRIGHT, 4);
    top->Add(hide, 0);
    hide->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        if (on_hide) on_hide();
    });

    text_ = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                           wxTE_MULTILINE | wxTE_READONLY | wxTE_RICH2 | wxHSCROLL);
    text_->SetFont(wxFont(wxFontInfo(9).Family(wxFONTFAMILY_TELETYPE)));

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(top, 0, wxEXPAND | wxALL, 2);
    sizer->Add(text_, 1, wxEXPAND);
    SetSizer(sizer);

    stop_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        if (on_stop) on_stop();
    });
    clear->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { this->clear(); });
}

void LogPanel::append(const wxString& text, const wxColour& colour)
{
    wxColour c = colour;
    if (!c.IsOk()) {
        wxString lower = text.Lower();
        if (lower.Contains("error") || lower.Contains("failed") || lower.Contains("*** "))
            c = wxColour(200, 40, 40);
        else if (lower.Contains("warning"))
            c = wxColour(190, 110, 0);
        else
            c = wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOWTEXT);
    }
    text_->SetDefaultStyle(wxTextAttr(c));
    text_->AppendText(text);
    text_->ShowPosition(text_->GetLastPosition());
}

void LogPanel::set_status(const wxString& status)
{
    status_->SetLabel(status);
    if (on_status) on_status(status);
}
void LogPanel::set_running(bool running) { stop_->Enable(running); }
void LogPanel::clear() { text_->Clear(); }

// ---- CommandRunner --------------------------------------------------------

CommandRunner::CommandRunner(LogPanel* log) : log_(log), timer_(this)
{
    Bind(wxEVT_TIMER, &CommandRunner::on_timer, this);
    Bind(wxEVT_END_PROCESS, &CommandRunner::on_end, this);
    log_->on_stop = [this] { stop(); };
}

CommandRunner::~CommandRunner()
{
    queue_.clear();
    if (process_) {
        process_->Detach(); // wx deletes it when it ends; do not call back into us
        wxProcess::Kill(pid_, wxSIGTERM, wxKILL_CHILDREN);
        process_ = nullptr;
    }
}

void CommandRunner::run(const std::string& title, const std::string& command, const fs::path& cwd,
                        std::function<void(int)> done)
{
    queue_.push_back(Job{title, command, cwd, std::move(done)});
    if (!busy()) start_next();
}

void CommandRunner::launch(const std::string& command, const fs::path& cwd)
{
    log_->append("$ " + wxString::FromUTF8(command) + "   (in its own window)\n",
                 wxColour(90, 90, 160));
    wxExecuteEnv env;
    env.cwd = wxString::FromUTF8(cwd.string());
    std::string full = "exec setsid sh -c " + shell_quote(command) + " >/dev/null 2>&1";
    const char* argv[] = {"/bin/sh", "-c", full.c_str(), nullptr};
    if (wxExecute(argv, wxEXEC_ASYNC | wxEXEC_NOEVENTS, nullptr, &env) <= 0)
        log_->append("could not start the command\n", *wxRED);
}

void CommandRunner::start_next()
{
    if (queue_.empty()) return;
    current_ = std::move(queue_.front());
    queue_.pop_front();
    pending_.clear();

    log_->append("\n$ " + wxString::FromUTF8(current_.command) + "\n", wxColour(60, 90, 170));
    log_->set_status("Running: " + wxString::FromUTF8(current_.title));
    log_->set_running(true);

    process_ = new wxProcess(this);
    process_->Redirect();
    wxExecuteEnv env;
    env.cwd = wxString::FromUTF8(current_.cwd.string());
    // stderr into stdout so the order of messages is kept; no stdin
    std::string full = "exec 2>&1 </dev/null; " + current_.command;
    const char* argv[] = {"/bin/sh", "-c", full.c_str(), nullptr};
    started_ms_ = wxGetLocalTimeMillis();
    pid_ = wxExecute(argv, wxEXEC_ASYNC | wxEXEC_MAKE_GROUP_LEADER, process_, &env);
    if (pid_ <= 0) {
        delete process_;
        process_ = nullptr;
        log_->append("could not start /bin/sh\n", *wxRED);
        log_->set_running(false);
        if (current_.done) current_.done(-1);
        start_next();
        return;
    }
    timer_.Start(40);
}

void CommandRunner::drain()
{
    if (!process_) return;
    wxInputStream* in = process_->GetInputStream();
    if (!in) return;
    char buf[4096];
    while (process_->IsInputAvailable()) {
        in->Read(buf, sizeof buf); // returns what is available, may be < size
        size_t n = in->LastRead();
        if (n == 0) break;
        pending_.append(buf, n);
    }
    // print complete lines; keep the unfinished one for later
    auto last_nl = pending_.rfind('\n');
    if (last_nl == std::string::npos) return;
    std::string ready = pending_.substr(0, last_nl + 1);
    pending_.erase(0, last_nl + 1);
    std::size_t start = 0;
    while (start < ready.size()) {
        auto nl = ready.find('\n', start);
        log_->append(wxString::FromUTF8(ready.substr(start, nl - start + 1)));
        start = nl + 1;
    }
}

void CommandRunner::on_timer(wxTimerEvent&) { drain(); }

void CommandRunner::on_end(wxProcessEvent& event)
{
    timer_.Stop();
    drain();
    // whatever is left (EOF already reached, so this cannot block)
    if (process_ && process_->GetInputStream()) {
        wxInputStream* in = process_->GetInputStream();
        char buf[4096];
        while (in->CanRead()) {
            in->Read(buf, sizeof buf);
            if (in->LastRead() == 0) break;
            pending_.append(buf, in->LastRead());
        }
    }
    if (!pending_.empty()) {
        log_->append(wxString::FromUTF8(pending_) + "\n");
        pending_.clear();
    }
    int status = event.GetExitCode();
    double secs = (wxGetLocalTimeMillis() - started_ms_).ToDouble() / 1000.0;
    wxString msg = wxString::Format("%s: %s (exit %d, %.1f s)", wxString::FromUTF8(current_.title),
                                    status == 0 ? "finished" : "FAILED", status, secs);
    log_->append(msg + "\n", status == 0 ? wxColour(30, 140, 60) : wxColour(200, 40, 40));
    log_->set_status(msg);
    log_->set_running(false);
    delete process_;
    process_ = nullptr;
    pid_ = 0;
    Job finished = std::move(current_);
    if (finished.done) finished.done(status);
    start_next();
}

void CommandRunner::stop()
{
    queue_.clear();
    if (process_ && pid_ > 0) {
        log_->append("stopping...\n", wxColour(190, 110, 0));
        wxProcess::Kill(pid_, wxSIGTERM, wxKILL_CHILDREN);
    }
}

} // namespace pgui
