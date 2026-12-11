// cli.hpp -- the command-line side of project-gui.
//
//   project-gui                      open the GUI
//   project-gui DIR                  open the GUI on the project in DIR
//   project-gui new NAME [options]   create a project (see `project-gui help`)
//   project-gui regen [DIR]          rewrite .pgui/*.mk from project.pgui
//   project-gui import [DIR]         manage an existing directory
//   project-gui add-lib DIR ID...    add libraries (and regen)
//   project-gui remove-lib DIR ID... remove libraries (and regen)
//   project-gui libs [DIR]           the catalog, with what is installed
//   project-gui templates            the available templates
//   project-gui info [DIR]           a summary of a project
//
// Everything the GUI does to a project goes through the same core functions,
// so the CLI is also what the tests and scripts use.
#pragma once

namespace pgui {

// (int argc, char** argv)
// true when the arguments ask for a CLI subcommand rather than the GUI
bool is_cli_invocation(int argc, char** argv);

// (int argc, char** argv)
// runs the subcommand and returns the process exit status
int run_cli(int argc, char** argv);

} // namespace pgui
