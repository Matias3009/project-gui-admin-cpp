// ui.cpp -- the windows of the app, written in immediate-mode style.
#include "app_state.hpp"

#include <imgui.h>

void draw_ui(AppState& s)
{
    ImGui::SetNextWindowPos(ImVec2(20, 20), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(360, 0), ImGuiCond_FirstUseEver);
    ImGui::Begin("{{NAME}}");

    ImGui::Text("Hello from Dear ImGui %s", ImGui::GetVersion());
    ImGui::Separator();

    if (ImGui::Button("Click me")) ++s.clicks;   // true on the frame it is clicked
    ImGui::SameLine();
    ImGui::Text("clicked %d times", s.clicks);

    ImGui::SliderFloat("speed", &s.speed, 0.0f, 10.0f);
    ImGui::ColorEdit3("background", s.clear_color.data());
    ImGui::Checkbox("ImGui demo window", &s.show_demo);

    ImGui::Separator();
    ImGuiIO& io = ImGui::GetIO();
    ImGui::Text("%.1f FPS (%.2f ms/frame)", io.Framerate, 1000.0f / io.Framerate);
    ImGui::End();

    if (s.show_demo) ImGui::ShowDemoWindow(&s.show_demo);
}
