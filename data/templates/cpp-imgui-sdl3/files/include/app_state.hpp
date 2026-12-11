// app_state.hpp -- the data the UI edits, kept apart from the drawing code.
//
// Immediate-mode GUI in 30 seconds: there are no widget objects. Every frame
// the program calls ImGui::Button("Run"), ImGui::SliderFloat(...) and so on;
// each call draws the widget AND returns whether it was used this frame. So
// the state lives in YOUR variables (this struct), and the UI is a function
// of it, re-run 60 times per second.
#pragma once

#include <array>

// Everything the windows show or change.
struct AppState {
    // background color of the SDL window (RGBA, 0..1)
    std::array<float, 4> clear_color{0.10f, 0.12f, 0.16f, 1.0f};
    // value of the demo slider
    float speed = 1.0f;
    // how many times the button was pressed
    int clicks = 0;
    // whether ImGui's own demo window (imgui_demo.cpp) is open
    bool show_demo = false;
    // frames rendered since start
    long frames = 0;
};

// (AppState& state)
// builds this frame's windows (between ImGui::NewFrame and ImGui::Render)
void draw_ui(AppState& state);
