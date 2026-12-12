> **Status: implemented** -- see `src/modules/debugger/README.md` for where each part lives. Kept as the design record.

# Prompt: implement the Debugger module

You are working on **project-gui**, a C++20 program with a Dear ImGui GUI (SDL3 + OpenGL 3)
that manages C/C++ projects. Read `docs/prompts/README.md`, `CLAUDE.md` and
`include/modules/module.hpp` first. The module exists as a placeholder in
`src/modules/debugger/debugger_module.cpp`; replace the placeholder page
with the real feature described here.

## Goal

One click to debug the project with **gdb** (or **lldb**) **in a terminal**,
on the debug build, with the right program, arguments, init file and
breakpoints. Plus: attach to a running process, open a core dump, run under
valgrind. project-gui is not an IDE: it does not embed a debugger UI; it
prepares and launches the real one.

## Behaviour

Module page, top to bottom:

1. **Program**: a choice of what to debug. Executable projects:
   `bin/<target>-debug`. Library projects: every example program in
   `bin/debug/` (from `EXAMPLES_DIR`), plus test programs
   (`bin/debug/tests/*` after `make debug test`). Shows whether it exists
   and is newer than the sources; "Build debug variant" runs `make debug`.
2. **Arguments** (default: `[build] run_args`), **working directory**
   (default: project root), **environment** lines (`NAME=value`).
3. **Debugger**: gdb / lldb (from `[debug] debugger`), extra arguments
   (`[debug] args`).
4. **Breakpoints**: a list of `file:line` and function names with
   enable/disable checkboxes, Add / Remove / Clear. Stored in
   `.pgui/debug/breakpoints.gdb` as gdb commands (`break src/main.cpp:42`,
   disabled ones commented out), and translated to lldb syntax
   (`breakpoint set --file ... --line ...`) when lldb is selected.
5. Buttons:
   - **Debug** -> `make debug` through `ctx.runner`, then on success
     `ctx.runner->launch(settings.terminal_command(cmd), root)` where `cmd`
     is (gdb):
     `gdb -q -x .pgui/debug/gdbinit -x .pgui/debug/breakpoints.gdb --args bin/<target>-debug <args>`
     and (lldb):
     `lldb -s .pgui/debug/lldbinit -- bin/<target>-debug <args>`.
   - **Attach...** -> list processes of the program (`pgrep -a -f
     <program>`), pick one, launch `gdb -q -p <pid> -x ...`. If
     `/proc/sys/kernel/yama/ptrace_scope` is > 0, explain it and show the
     command (`sudo sysctl kernel.yama.ptrace_scope=0`) instead of failing
     silently.
   - **Core dumps** -> `coredumpctl list --no-pager <program>` in a list;
     "Open" launches `coredumpctl debug <pid>` (or `gdb <program> <core>`
     for a core file the user picks). Explain how to enable core dumps when
     none exist (`ulimit -c unlimited`, systemd-coredump).
   - **Valgrind** -> `valgrind --leak-check=full --track-origins=yes
     bin/<target> <args>` through `ctx.runner` (output in the log). Warn
     that valgrind and ASan do not mix: run it on a build without
     sanitizers (`make debug DEBUG_SAN=` builds one; offer it).

## Sanitizers and debuggers

The debug build uses `-fsanitize=address,undefined` by default. Put into
the generated `gdbinit` (the generator in `src/core/makefile_gen.cpp`
writes `.pgui/debug/gdbinit` only when it does not exist, keep that):

```
set environment ASAN_OPTIONS=abort_on_error=1:detect_leaks=0
set environment UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1
break __asan::ReportGenericError
```

so ASan stops inside gdb at the error (LeakSanitizer does not work under
ptrace, hence `detect_leaks=0`). Mention this on the page.

## Design

- Core, no GUI: `include/core/debug_launch.hpp` / `src/core/debug_launch.cpp`
  - `struct DebugTarget { std::filesystem::path program; std::string label; bool exists, stale; };`
  - `std::vector<DebugTarget> debug_targets(const Project&)` (exe, examples, tests)
  - `std::string gdb_command(const Project&, const DebugTarget&, const DebugOptions&)`
    and `lldb_command(...)`, `attach_command(...)`, `valgrind_command(...)`
    (all quoting with `shell_quote`)
  - `Breakpoints` load/save to `.pgui/debug/breakpoints.gdb`, `to_lldb()`
  - `int ptrace_scope()` (reads /proc, -1 when absent)
- GUI: `src/modules/debugger/debugger_panel.{hpp,cpp}`; the module's
  `draw()` draws it, `implemented()` returns true,
  `on_project_changed()` reloads targets and breakpoints.
- Settings (`[debug]` in project.pgui): `debugger = gdb`, `args =`,
  `env =` (space-separated NAME=value), `cwd =`, `program =` (last choice).
  Read and write with `Project::extra()/set_extra()`, then `ctx.mark_dirty()`.

## Tests (`tests/test_core.cpp`)

- command builders: quoting of arguments with spaces and quotes; gdb vs lldb;
  library projects pick `bin/debug/<example>`.
- breakpoints: round trip through the file, disabled entries, lldb
  translation.
- `debug_targets()` on a blank executable and a blank library project
  created with `create_project()` in a temp dir.

## Acceptance checklist

- [ ] On `cpp-hello`: set a breakpoint on `Greeter::greet`, press Debug: a
      terminal opens with gdb stopped there.
- [ ] On `cpp-mochi-lib`: the program list offers `demo`, `plugin_demo`,
      `demo-static` (debug variants) and debugging one works.
- [ ] Introduce a heap overflow in a template: Debug stops at the ASan
      report inside gdb.
- [ ] Attach and Core dumps explain ptrace_scope / missing cores instead of
      failing silently.
- [ ] `make test` passes; no GUI freeze; warning-free with g++ and clang++.
- [ ] README and the module page describe the feature; placeholder text gone.
