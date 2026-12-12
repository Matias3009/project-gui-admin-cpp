// command_runner.hpp -- runs shell commands without freezing the window and
// streams their output into the log panel.
//
// One command runs at a time; run() while busy queues the command. Output
// (stdout and stderr merged) is read from a non-blocking pipe by poll(),
// which the main loop calls every frame. Lines with "error" are shown in
// red, "warning" in orange. stop() kills the whole process group (make and
// the compilers it started).
//
// launch() is for programs that get their own window (a terminal running the
// user's program, the editor): they are started and forgotten.
#pragma once

#include <imgui.h>

#include <chrono>
#include <deque>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include <sys/types.h>

namespace pgui {

// The bottom panel: a status line, Stop/Clear/Copy/Hide buttons and the output.
class LogPanel {
public:
    // (const std::string& text, const ImVec4* colour)
    // appends TEXT (may contain several lines) in COLOUR, or auto-coloured
    void append(const std::string& text, const ImVec4* colour = nullptr);

    // (const std::string& status)
    // sets the status line ("Running make...", "Finished (exit 0)")
    void set_status(const std::string& status);

    // the current status line
    const std::string& status() const { return status_; }

    // (bool running) enables the Stop button while a command runs
    void set_running(bool running) { running_ = running; }

    // removes all text
    void clear();

    // draws the panel into the current window
    void draw();

    // runs when Stop is pressed (set by CommandRunner)
    std::function<void()> on_stop;

    // runs when the hide button is pressed (MainFrame collapses the panel)
    std::function<void()> on_hide;

private:
    struct Line {
        std::string text;
        ImU32 colour;
    };
    std::deque<Line> lines_;
    std::string status_ = "Output";
    bool running_ = false;
    // scroll to the end at the next frame
    bool scroll_ = false;
};

// Asynchronous command execution with a queue.
class CommandRunner {
public:
    // (LogPanel* log)
    // output goes to LOG (owned by the window, must outlive the runner)
    explicit CommandRunner(LogPanel* log);
    ~CommandRunner();

    CommandRunner(const CommandRunner&) = delete;
    CommandRunner& operator=(const CommandRunner&) = delete;

    // (const std::string& title, const std::string& command, const std::filesystem::path& cwd,
    //  std::function<void(int)> done = {})
    // queues COMMAND (run with /bin/sh -c in CWD); DONE gets the exit status
    void run(const std::string& title, const std::string& command,
             const std::filesystem::path& cwd, std::function<void(int)> done = {});

    // (const std::string& command, const std::filesystem::path& cwd)
    // starts COMMAND detached (terminals, editors, file managers)
    void launch(const std::string& command, const std::filesystem::path& cwd);

    // true while a command runs
    bool busy() const { return pid_ > 0; }

    // kills the running command and drops the queue
    void stop();

    // reads the running command's output and notices its end (main loop,
    // every frame)
    void poll();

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
    // copies what the process wrote into the log; false at end of file
    bool drain();
    // (int status) the command ended
    void finish(int status);

    LogPanel* log_;
    std::deque<Job> queue_;
    Job current_;
    pid_t pid_ = 0;
    int fd_ = -1;
    // partial line kept until its '\n' arrives (for colouring whole lines)
    std::string pending_;
    std::chrono::steady_clock::time_point started_;
};

} // namespace pgui
