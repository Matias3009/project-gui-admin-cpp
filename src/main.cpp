// main.cpp -- entry point: a CLI subcommand, or the GUI.
//
// `project-gui new ...`, `project-gui regen` and the other subcommands run
// without opening a window (and without needing a display); anything else
// opens the Dear ImGui window (SDL3 + OpenGL 3).
#include "cli/cli.hpp"
#include "gui/main_frame.hpp"

int main(int argc, char** argv)
{
    if (pgui::is_cli_invocation(argc, argv)) return pgui::run_cli(argc, argv);
    return pgui::run_gui(argc, argv);
}
