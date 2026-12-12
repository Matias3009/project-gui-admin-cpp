// gui_thread.hpp -- hand work from worker threads back to the GUI thread.
//
// ImGui may only be touched from the thread that runs the main loop. A
// worker (analysis, compile_commands.json, flame graph rendering) calls
// post(); the main loop calls drain() once per frame and runs the queued
// functions in order. post() also wakes the loop when it sleeps waiting for
// events.
#pragma once

#include <functional>

namespace pgui::gui {

// (std::function<void()> fn)
// runs FN on the GUI thread at the next frame; safe from any thread
void post(std::function<void()> fn);

// runs everything posted so far (main loop only)
void drain();

// drops whatever is still queued (at shutdown, before the objects the
// functions refer to are destroyed)
void discard();

// (std::function<void()> wake)
// how post() wakes a sleeping main loop (set once by the main loop)
void set_waker(std::function<void()> wake);

} // namespace pgui::gui
