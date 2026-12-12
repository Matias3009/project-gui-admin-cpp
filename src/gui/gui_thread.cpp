// gui_thread.cpp -- the queue of functions posted to the GUI thread.
#include "gui/gui_thread.hpp"

#include <deque>
#include <mutex>
#include <utility>

namespace pgui::gui {

namespace {

std::mutex& lock()
{
    static std::mutex m;
    return m;
}

std::deque<std::function<void()>>& queue()
{
    static std::deque<std::function<void()>> q;
    return q;
}

std::function<void()>& waker()
{
    static std::function<void()> w;
    return w;
}

} // namespace

void post(std::function<void()> fn)
{
    std::function<void()> wake;
    {
        std::lock_guard<std::mutex> g(lock());
        queue().push_back(std::move(fn));
        wake = waker();
    }
    if (wake) wake();
}

void drain()
{
    std::deque<std::function<void()>> ready;
    {
        std::lock_guard<std::mutex> g(lock());
        ready.swap(queue());
    }
    for (auto& fn : ready)
        if (fn) fn();
}

void discard()
{
    std::lock_guard<std::mutex> g(lock());
    queue().clear();
}

void set_waker(std::function<void()> wake)
{
    std::lock_guard<std::mutex> g(lock());
    waker() = std::move(wake);
}

} // namespace pgui::gui
