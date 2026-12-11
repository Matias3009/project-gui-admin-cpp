// main.cpp -- entry point: a CLI subcommand, or the GUI.
//
// `project-gui new ...`, `project-gui regen` and the other subcommands run
// without opening a window (and without needing a display); anything else
// starts the wxWidgets application.
#include "cli/cli.hpp"
#include "gui/main_frame.hpp"

#include <wx/app.h>

wxIMPLEMENT_APP_NO_MAIN(pgui::PguiApp);

int main(int argc, char** argv)
{
    if (pgui::is_cli_invocation(argc, argv)) return pgui::run_cli(argc, argv);
    return wxEntry(argc, argv);
}
