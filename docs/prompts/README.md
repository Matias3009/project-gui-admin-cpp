# Implementation prompts for the tool modules

The tool modules are specified here, one file per module, written so that
a person or Claude Code can implement them without further context. All
three are now **implemented**; the prompts are kept as design records
(each module's README in `src/modules/<id>/` maps them to the code). Each
module is a tab of its own in the main window.

| Module | Status | Prompt | Code | Settings in `project.pgui` |
|--------|--------|--------|------|----------------------------|
| Function graph | done | [callgraph.md](callgraph.md) | `src/modules/callgraph/`, `src/core/callgraph*.cpp`, `src/core/graph_layout.cpp` | `[analysis]` |
| Debugger | done | [debugger.md](debugger.md) | `src/modules/debugger/` | `[debug]` |
| Profiler & flame graphs | done | [profiler.md](profiler.md) | `src/modules/profiler/` | `[profile]` |

The function graph is a worked example of what the other two need: core
logic with tests in `src/core`, a panel class drawn every frame
(immediate mode) from the module's `draw()`, background work on a
`std::thread` that reports back with `gui::post()` (`gui/gui_thread.hpp`;
joined when the panel goes away), and
`on_project_changed()` to reload. The JSON reader/writer
(`include/core/json.hpp`) and `Settings::editor_line_command()` (open the
editor at a line) are there to reuse.

## Using a prompt with Claude Code

From the repository root:

```
claude "Implement the module described in docs/prompts/profiler.md"
```

or open the module page in project-gui and press **Copy prompt to
clipboard**, then paste it. Each prompt starts with the context (where the
code goes, what already exists), then the behaviour, the design, the tests,
and an acceptance checklist.

## What is already in place for every module

- **Plug-in point**: `include/modules/module.hpp` (`ToolModule`). A module
  overrides `draw()` to replace the placeholder page and sets
  `implemented()` to true. Registration: `src/modules/registry.cpp`.
- **Shared state**: `ProjectContext` (`include/gui/project_context.hpp`):
  the open `Project`, the library catalog, `Settings` (editor and terminal
  commands), and the `CommandRunner` that runs shell commands asynchronously
  with output in the log panel (`run()`), or detached in their own window
  (`launch()`, e.g. a terminal with gdb).
- **Settings storage**: unknown sections of `project.pgui` are preserved,
  and `Project::extra()/set_extra()` read and write them. Defaults are
  written by `Project::sync_to_raw()` (`[debug] debugger = gdb`,
  `[profile] tool = perf`, `[analysis] callgraph_backend = clang`).
- **Directories** in every managed project, created by the generator:
  `.pgui/analysis/` and `.pgui/profile/` (git-ignored, for caches and
  results) and `.pgui/debug/` (committed; already holds a `gdbinit`).
- **Build variants** in the generated `.pgui/rules.mk`:
  `make debug` (-O0 -g3 + sanitizers, `bin/<target>-debug`),
  `make profile` (-O2 -g -fno-omit-frame-pointer, `bin/<target>-profile`),
  `make compdb` (compile_commands.json through bear). Library projects put
  the variants in `bin/debug/`, `lib/debug/` (and `profile/`) instead.

## Rules every implementation follows

- Code that does not need the GUI goes in `include/core/` + `src/core/`
  and gets unit tests in `tests/test_core.cpp` (`make test`, no display).
  The ImGui page only shows and triggers.
- Never block the GUI thread: long work goes through `CommandRunner` or a
  `std::thread` that reports back with `gui::post()`.
- Comments directly above declarations are the documentation (minidoc
  style, see the existing headers); `make docs` exports them.
- C++20, GNU make, g++ (clang must also compile it), `-Wall -Wextra
  -Wpedantic -Wshadow` clean. No CMake.
- project-gui is a project manager, not an IDE: prefer launching the real
  tools (gdb in a terminal, the SVG in the browser, the editor at a line)
  over re-implementing them.
