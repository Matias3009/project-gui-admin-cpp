# src/modules/debugger -- Debugger

Status: **implemented** (spec and design record:
[`docs/prompts/debugger.md`](../../../docs/prompts/debugger.md)).

| File | |
|------|---|
| `debugger_module.cpp` | the `ToolModule` and its page: program, `[debug]` settings, breakpoints, Debug / Attach / Core dump / Valgrind |
| `src/core/debug_launch.cpp` | `[debug]` options, breakpoints file (`.pgui/debug/breakpoints.gdb` + `.lldb`), gdb/lldb/attach/core/valgrind command lines, the Emacs `M-x gdb` launcher, ptrace check |
| `src/core/run_targets.cpp` | the programs of each build variant (normal, debug, profile, valgrind) and how to build them |

The debugger runs in a terminal (`Settings::terminal_command`) or in Emacs
(`Settings::debug_frontend`); builds go through `CommandRunner`. The core
files are unit-tested in `tests/test_core.cpp` (`test_debugger`).
