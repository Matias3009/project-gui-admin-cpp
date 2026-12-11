// command_runner.hpp -- runs shell commands without freezing the window and
// streams their output into the log panel.
//
// One command runs at a time; run() while busy queues the command. Output
// (stdout and stderr merged) is read every 40 ms by a timer. Lines with
// "error" are shown in red, "warning" in orange. stop() kills the whole
// process group (make and the compilers it started).
//
// launch() is for programs that get their own window (a terminal running the
// user's program, the editor): they are started and forgotten.
#pragma once

#include <wx/panel.h>
#include <wx/process.h>
#include <wx/textctrl.h>
#include <wx/timer.h>

#include <deque>
#include <filesystem>
#include <functional>
#include <string>

class wxStaticText;
class wxButton;

namespace pgui {

// The bottom panel: a status line, Stop/Clear buttons and the output text.
class LogPanel : public wxPanel {
public:
    // (wxWindow* parent)
    // builds the panel
    explicit LogPanel(wxWindow* parent);

    // (const wxString& text, const wxColour& colour = wxNullColour)
    // appends TEXT (may contain several lines) in COLOUR, or auto-coloured
    void append(const wxString& text, const wxColour& colour = wxNullColour);

    // (const wxString& status)
    // sets the status line ("Running make...", "Finished (exit 0)")
    void set_status(const wxString& status);

    // (bool running)
    // enables the Stop button while a command runs
    void set_running(bool running);

    // removes all text
    void clear();

    // runs when Stop is pressed (set by CommandRunner)
    std::function<void()> on_stop;

    // runs when the hide button is pressed (MainFrame collapses the panel)
    std::function<void()> on_hide;

    // gets every status line too (MainFrame shows it in the status bar,
    // which stays visible when the panel is hidden)
    std::function<void(const wxString&)> on_status;

private:
    wxTextCtrl* text_ = nullptr;
    wxStaticText* status_ = nullptr;
    wxButton* stop_ = nullptr;
};

// Asynchronous command execution with a queue.
class CommandRunner : public wxEvtHandler {
public:
    // (LogPanel* log)
    // output goes to LOG (owned by the window, must outlive the runner)
    explicit CommandRunner(LogPanel* log);
    ~CommandRunner() override;

    // (const std::string& title, const std::string& command, const std::filesystem::path& cwd,
    //  std::function<void(int)> done = {})
    // queues COMMAND (run with /bin/sh -c in CWD); DONE gets the exit status
    void run(const std::string& title, const std::string& command,
             const std::filesystem::path& cwd, std::function<void(int)> done = {});

    // (const std::string& command, const std::filesystem::path& cwd)
    // starts COMMAND detached (terminals, editors, file managers)
    void launch(const std::string& command, const std::filesystem::path& cwd);

    // true while a command runs
    bool busy() const { return process_ != nullptr; }

    // kills the running command and drops the queue
    void stop();

    // the log panel
    LogPanel* log() const { return log_; }

private:
    struct Job {
        std::string title, command;
        std::filesystem::path cwd;
        std::function<void(int)> done;
    };

    // starts the next queued job, if any
    void start_next();
    // copies what the process wrote into the log
    void drain();
    void on_timer(wxTimerEvent&);
    void on_end(wxProcessEvent& event);

    LogPanel* log_;
    std::deque<Job> queue_;
    Job current_;
    wxProcess* process_ = nullptr;
    long pid_ = 0;
    wxTimer timer_;
    // partial line kept until its '\n' arrives (for colouring whole lines)
    std::string pending_;
    wxLongLong started_ms_ = 0;
};

} // namespace pgui
