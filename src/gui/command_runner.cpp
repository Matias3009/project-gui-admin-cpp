// command_runner.cpp -- asynchronous commands and the log panel.
#include "gui/command_runner.hpp"

#include "core/strings.hpp"
#include "gui/widgets.hpp"

#include <cerrno>
#include <cfloat>
#include <csignal>
#include <cstdio>

#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

namespace pgui {

namespace fs = std::filesystem;

namespace {

// keep the panel responsive: older lines are dropped
constexpr std::size_t kMaxLines = 20000;

std::string lower(std::string s)
{
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// (int raw) a waitpid() status as an exit code (128 + signal when killed)
int exit_code(int raw)
{
    if (WIFEXITED(raw)) return WEXITSTATUS(raw);
    if (WIFSIGNALED(raw)) return 128 + WTERMSIG(raw);
    return -1;
}

} // namespace

// ---- LogPanel -------------------------------------------------------------

void LogPanel::append(const std::string& text, const ImVec4* colour)
{
    ImU32 c = 0;
    if (colour) {
        c = ImGui::ColorConvertFloat4ToU32(*colour);
    } else {
        std::string l = lower(text);
        if (l.find("error") != std::string::npos || l.find("failed") != std::string::npos ||
            l.find("*** ") != std::string::npos)
            c = ImGui::ColorConvertFloat4ToU32(ui::kError);
        else if (l.find("warning") != std::string::npos)
            c = ImGui::ColorConvertFloat4ToU32(ui::kWarning);
    }
    // one entry per line; a text without a final '\n' still makes a line
    std::size_t start = 0;
    while (start < text.size()) {
        auto nl = text.find('\n', start);
        std::size_t end = nl == std::string::npos ? text.size() : nl;
        lines_.push_back({text.substr(start, end - start), c});
        if (nl == std::string::npos) break;
        start = nl + 1;
    }
    if (text.empty()) lines_.push_back({"", c});
    while (lines_.size() > kMaxLines) lines_.pop_front();
    scroll_ = true;
}

void LogPanel::set_status(const std::string& status) { status_ = status; }

void LogPanel::clear() { lines_.clear(); }

void LogPanel::draw()
{
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(status_.c_str());
    // the buttons on the right of the same line
    const ImGuiStyle& s = ImGui::GetStyle();
    auto width = [&](const char* t) { return ImGui::CalcTextSize(t).x + s.FramePadding.x * 2; };
    float buttons = width("Stop") + width("Clear") + width("Copy") + width("Hide") + s.ItemSpacing.x * 3;
    ImGui::SameLine();
    if (float avail = ImGui::GetContentRegionAvail().x; avail > buttons)
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + avail - buttons);
    ImGui::BeginDisabled(!running_);
    if (ImGui::Button("Stop") && on_stop) on_stop();
    ImGui::EndDisabled();
    ui::tip("Stop the running command (Ctrl+.)");
    ImGui::SameLine();
    if (ImGui::Button("Clear")) clear();
    ImGui::SameLine();
    if (ImGui::Button("Copy")) {
        std::string all;
        for (const auto& l : lines_) all += l.text + "\n";
        ImGui::SetClipboardText(all.c_str());
    }
    ui::tip("Copy the whole output to the clipboard");
    ImGui::SameLine();
    if (ImGui::Button("Hide") && on_hide) on_hide();
    ui::tip("Hide the output panel (Ctrl+J shows it again)");

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
    ImGui::BeginChild("##output", ImVec2(0, 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
    ImGui::PushFont(ui::fonts().mono, 0.0f);
    // follow the end unless the user scrolled up
    bool at_end = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 2;
    ImGuiListClipper clip;
    clip.Begin(static_cast<int>(lines_.size()));
    while (clip.Step())
        for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
            const Line& l = lines_[static_cast<std::size_t>(i)];
            if (l.colour) ImGui::PushStyleColor(ImGuiCol_Text, l.colour);
            ImGui::TextUnformatted(l.text.c_str(), l.text.c_str() + l.text.size());
            if (l.colour) ImGui::PopStyleColor();
        }
    if (scroll_ && at_end) ImGui::SetScrollHereY(1.0f);
    scroll_ = false;
    ImGui::PopFont();
    ImGui::EndChild();
    ImGui::PopStyleColor();
}

// ---- CommandRunner --------------------------------------------------------

CommandRunner::CommandRunner(LogPanel* log) : log_(log)
{
    log_->on_stop = [this] { stop(); };
}

CommandRunner::~CommandRunner()
{
    queue_.clear();
    if (pid_ > 0) {
        kill(-pid_, SIGTERM);
        waitpid(pid_, nullptr, 0);
    }
    if (fd_ >= 0) close(fd_);
    log_->on_stop = nullptr;
}

void CommandRunner::run(const std::string& title, const std::string& command, const fs::path& cwd,
                        std::function<void(int)> done)
{
    queue_.push_back(Job{title, command, cwd, std::move(done)});
    if (!busy()) start_next();
}

void CommandRunner::launch(const std::string& command, const fs::path& cwd)
{
    log_->append("$ " + command + "   (in its own window)\n", &ui::kLaunch);
    // prepared before fork(): the child may only make async-signal-safe calls
    std::string dir = cwd.string();
    const char* argv[] = {"/bin/sh", "-c", command.c_str(), nullptr};
    pid_t child = fork();
    if (child < 0) {
        log_->append("could not start the command\n", &ui::kError);
        return;
    }
    if (child == 0) {
        // the grandchild gets its own session and is adopted by init, so
        // nothing waits for it and it survives project-gui
        if (fork() != 0) _exit(0);
        setsid();
        if (!dir.empty() && chdir(dir.c_str()) != 0) _exit(127);
        int null = open("/dev/null", O_RDWR);
        if (null >= 0) {
            dup2(null, 0);
            dup2(null, 1);
            dup2(null, 2);
        }
        execv("/bin/sh", const_cast<char* const*>(argv));
        _exit(127);
    }
    waitpid(child, nullptr, 0);
}

void CommandRunner::start_next()
{
    if (queue_.empty()) return;
    current_ = std::move(queue_.front());
    queue_.pop_front();
    pending_.clear();

    log_->append("\n$ " + current_.command + "\n", &ui::kCommand);
    log_->set_status("Running: " + current_.title);
    log_->set_running(true);

    int pipefd[2];
    if (pipe(pipefd) != 0) {
        log_->append("could not create a pipe\n", &ui::kError);
        finish(-1);
        return;
    }
    // stderr into stdout so the order of messages is kept; no stdin
    std::string dir = current_.cwd.string();
    const char* argv[] = {"/bin/sh", "-c", current_.command.c_str(), nullptr};
    started_ = std::chrono::steady_clock::now();
    pid_t pid = fork();
    if (pid == 0) {
        setpgid(0, 0); // its own process group: stop() kills make and its children
        if (!dir.empty() && chdir(dir.c_str()) != 0) _exit(127);
        int null = open("/dev/null", O_RDONLY);
        if (null >= 0) dup2(null, 0);
        dup2(pipefd[1], 1);
        dup2(pipefd[1], 2);
        close(pipefd[0]);
        close(pipefd[1]);
        execv("/bin/sh", const_cast<char* const*>(argv));
        _exit(127);
    }
    close(pipefd[1]);
    if (pid < 0) {
        close(pipefd[0]);
        log_->append("could not start /bin/sh\n", &ui::kError);
        finish(-1);
        return;
    }
    setpgid(pid, pid); // also from here: no race with an early stop()
    pid_ = pid;
    fd_ = pipefd[0];
    fcntl(fd_, F_SETFL, fcntl(fd_, F_GETFL) | O_NONBLOCK);
    fcntl(fd_, F_SETFD, FD_CLOEXEC);
}

bool CommandRunner::drain()
{
    if (fd_ < 0) return false;
    bool open_ = true;
    char buf[8192];
    for (;;) {
        ssize_t n = read(fd_, buf, sizeof buf);
        if (n > 0) {
            pending_.append(buf, static_cast<std::size_t>(n));
            continue;
        }
        if (n == 0) open_ = false; // end of file
        else if (errno == EINTR) continue;
        else if (errno != EAGAIN && errno != EWOULDBLOCK) open_ = false;
        break;
    }
    // print complete lines; keep the unfinished one for later
    auto last_nl = pending_.rfind('\n');
    if (last_nl != std::string::npos) {
        std::string ready = pending_.substr(0, last_nl + 1);
        pending_.erase(0, last_nl + 1);
        std::size_t start = 0;
        while (start < ready.size()) {
            auto nl = ready.find('\n', start);
            log_->append(ready.substr(start, nl - start + 1));
            start = nl + 1;
        }
    }
    return open_;
}

void CommandRunner::poll()
{
    if (pid_ <= 0) return;
    drain();
    int raw = 0;
    pid_t r = waitpid(pid_, &raw, WNOHANG);
    if (r == 0) return; // still running
    // ended (or vanished): read what is left without waiting for programs it
    // started in the background, which may keep the pipe open
    drain();
    finish(r == pid_ ? exit_code(raw) : -1);
}

void CommandRunner::finish(int status)
{
    if (fd_ >= 0) close(fd_);
    fd_ = -1;
    pid_ = 0;
    if (!pending_.empty()) {
        log_->append(pending_ + "\n");
        pending_.clear();
    }
    double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - started_).count();
    char msg[512];
    std::snprintf(msg, sizeof msg, "%s: %s (exit %d, %.1f s)", current_.title.c_str(),
                  status == 0 ? "finished" : "FAILED", status, secs);
    log_->append(std::string(msg) + "\n", status == 0 ? &ui::kOk : &ui::kError);
    log_->set_status(msg);
    log_->set_running(false);
    Job finished = std::move(current_);
    current_ = Job{};
    if (finished.done) finished.done(status);
    if (!busy()) start_next();
}

void CommandRunner::stop()
{
    queue_.clear();
    if (pid_ > 0) {
        log_->append("stopping...\n", &ui::kWarning);
        kill(-pid_, SIGTERM);
    }
}

} // namespace pgui
